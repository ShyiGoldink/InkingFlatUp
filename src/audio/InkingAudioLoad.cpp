#include "InkingAudioState.h"

#include <thread/TaskQueue.h>

#include <any>
#include <chrono>
#include <string>
#include <utility>
#include <vector>

namespace {

InkingSoundId FindLoaded(const std::string& cacheKey) {
    AudioState& audio = AudioStateInstance();
    for (std::size_t i = 0; i < audio.sounds.size(); ++i) {
        if (audio.sounds[i].cacheKey == cacheKey
            && audio.sounds[i].state != InkingAudioLoadState::Failed) {
            return static_cast<InkingSoundId>(i + 1);
        }
    }
    return InkingInvalidSound;
}

float DurationOfAudio(MIX_Audio* audio) {
    if (audio == nullptr) {
        return 0.0f;
    }
    const Sint64 frames = MIX_GetAudioDuration(audio);
    if (frames <= 0) {
        return 0.0f;
    }
    const Sint64 ms = MIX_AudioFramesToMS(audio, frames);
    return static_cast<float>(ms) / 1000.0f;
}

// 同步与异步 worker 共用；字节已在 payload.ownedBytes：InMemory 直接零拷贝引用，Streaming/Auto 先流式建拿时长、Auto 判短再换整段
bool LoadAudioPayload(MIX_Mixer* mixer, InkingAudioLoadMode mode, AudioPayload& payload) {
    const std::uint8_t* data = payload.ownedBytes.data();
    const std::size_t size = payload.ownedBytes.size();
    if (mode == InkingAudioLoadMode::InMemory) {
        payload.audio = MIX_LoadAudioNoCopy(mixer, data, size, false);
        if (payload.audio == nullptr) {
            return false;
        }
        payload.streaming = false;
        payload.durationSeconds = DurationOfAudio(payload.audio);
        return true;
    }
    payload.memStream = SDL_IOFromConstMem(data, size);
    if (payload.memStream == nullptr) {
        return false;
    }
    payload.audio = MIX_LoadAudio_IO(mixer, payload.memStream, false, false);
    if (payload.audio == nullptr) {
        return false;
    }
    payload.streaming = true;
    payload.durationSeconds = DurationOfAudio(payload.audio);
    if (mode == InkingAudioLoadMode::Auto && payload.durationSeconds > 0.0f
        && payload.durationSeconds <= InkingStreamingThresholdSeconds) {
        MIX_Audio* decoded = MIX_LoadAudioNoCopy(mixer, data, size, false);
        if (decoded != nullptr) {
            MIX_DestroyAudio(payload.audio);
            payload.audio = nullptr;
            SDL_CloseIO(payload.memStream);
            payload.memStream = nullptr;
            payload.audio = decoded;
            payload.streaming = false;
        }
    }
    return true;
}

}  // namespace

InkingSoundId InkingAudioLoad(std::uint32_t assetId, InkingAudioLoadMode mode) {
    AudioState& audio = AudioStateInstance();
    MIX_Mixer* mixer = audio.mixer.load();
    if (assetId == 0u || mixer == nullptr) {
        return InkingInvalidSound;
    }
    const std::string cacheKey = "asset:" + std::to_string(assetId);
    const InkingSoundId cached = FindLoaded(cacheKey);
    if (cached != InkingInvalidSound) {
        return cached;
    }

    std::vector<std::uint8_t> bytes;
    std::string displayName;
    std::string error;
    if (!ReadAudioAsset(assetId, bytes, displayName, error)) {
        ++audio.stats.loadFailures;
        AudioLogWarn("加载失败 " + error + "：" + SDL_GetError());
        return InkingInvalidSound;
    }

    AudioPayload payload;
    payload.ownedBytes = std::move(bytes);
    if (!LoadAudioPayload(mixer, mode, payload)) {
        AudioDestroyPayload(payload);
        ++audio.stats.loadFailures;
        AudioLogWarn("解码失败 " + displayName + "：" + SDL_GetError());
        return InkingInvalidSound;
    }

    Sound sound;
    sound.payload = std::move(payload);
    sound.name = displayName;
    sound.cacheKey = cacheKey;
    sound.state = InkingAudioLoadState::Ready;
    audio.sounds.push_back(std::move(sound));
    ++audio.stats.loads;
    ++audio.stats.loadsCompleted;
    return static_cast<InkingSoundId>(audio.sounds.size());
}

InkingSoundId InkingAudioLoadAsync(std::uint32_t assetId, InkingAudioLoadMode mode) {
    AudioState& audio = AudioStateInstance();
    if (assetId == 0u || audio.mixer.load() == nullptr) {
        return InkingInvalidSound;
    }
    const std::string cacheKey = "asset:" + std::to_string(assetId);
    const InkingSoundId cached = FindLoaded(cacheKey);
    if (cached != InkingInvalidSound) {
        return cached;
    }

    Sound sound;
    sound.name = "asset#" + std::to_string(assetId);
    sound.cacheKey = cacheKey;
    sound.state = InkingAudioLoadState::Loading;
    audio.sounds.push_back(std::move(sound));
    const InkingSoundId id = static_cast<InkingSoundId>(audio.sounds.size());

    AudioState::Request request;
    request.id = id;
    request.assetId = assetId;
    request.mode = mode;
    audio.waiting.push_back(std::move(request));
    return id;
}

InkingSoundId InkingAudioLoadFromMemory(const void* data, std::size_t size,
                            const std::string& name) {
    AudioState& audio = AudioStateInstance();
    MIX_Mixer* mixer = audio.mixer.load();
    if (data == nullptr || size == 0u || mixer == nullptr) {
        return InkingInvalidSound;
    }
    const std::string cacheKey = "mem:" + name;
    const InkingSoundId cached = FindLoaded(cacheKey);
    if (cached != InkingInvalidSound) {
        return cached;
    }

    AudioPayload payload;
    const std::uint8_t* bytes = static_cast<const std::uint8_t*>(data);
    payload.ownedBytes.assign(bytes, bytes + size);
    if (!LoadAudioPayload(mixer, InkingAudioLoadMode::InMemory, payload)) {
        AudioDestroyPayload(payload);
        ++audio.stats.loadFailures;
        AudioLogWarn("从内存加载失败：" + name + "（" + SDL_GetError() + "）");
        return InkingInvalidSound;
    }

    Sound sound;
    sound.payload = std::move(payload);
    sound.name = name;
    sound.cacheKey = cacheKey;
    sound.state = InkingAudioLoadState::Ready;
    audio.sounds.push_back(std::move(sound));
    ++audio.stats.loads;
    ++audio.stats.loadsCompleted;
    return static_cast<InkingSoundId>(audio.sounds.size());
}

void InkingAudioPreload(const std::vector<std::uint32_t>& assetIds) {
    for (std::uint32_t assetId : assetIds) {
        InkingAudioLoadAsync(assetId, InkingAudioLoadMode::Auto);
    }
}

InkingAudioLoadState InkingAudioLoadStateOf(InkingSoundId id) {
    const Sound* sound = AudioFindSound(id);
    return sound != nullptr ? sound->state : InkingAudioLoadState::None;
}

bool InkingAudioIsReady(InkingSoundId id) {
    const Sound* sound = AudioFindSound(id);
    return sound != nullptr && sound->state == InkingAudioLoadState::Ready
        && sound->payload.audio != nullptr;
}

float InkingAudioDurationSeconds(InkingSoundId id) {
    const Sound* sound = AudioFindSound(id);
    return sound != nullptr ? sound->payload.durationSeconds : 0.0f;
}

void AudioQueueDecode(InkingSoundId id, std::uint32_t assetId, InkingAudioLoadMode mode) {
    AudioState& audio = AudioStateInstance();
    audio.inFlight.fetch_add(1);
    auto task = InkingTask<std::any>{};
    task.action = [id, assetId, mode](const std::vector<std::any>&) -> std::any {
        AudioState& state = AudioStateInstance();
        const std::uint64_t generation = state.generation.load();
        MIX_Mixer* mixer = state.mixer.load();
        if (mixer == nullptr) {
            state.inFlight.fetch_sub(1);
            return {};
        }

        const auto started = std::chrono::steady_clock::now();
        std::vector<std::uint8_t> bytes;
        std::string displayName;
        std::string error;
        AudioState::Completed completed;
        completed.id = id;
        completed.generation = generation;
        if (ReadAudioAsset(assetId, bytes, displayName, error)) {
            AudioPayload payload;
            payload.ownedBytes = std::move(bytes);
            if (LoadAudioPayload(mixer, mode, payload)) {
                completed.payload = std::move(payload);
                completed.displayName = displayName;
            }
        }
        const auto finished = std::chrono::steady_clock::now();
        completed.micros = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(finished - started)
                .count());
        {
            std::lock_guard<std::mutex> lock(state.doneMutex);
            state.done.push_back(std::move(completed));
        }
        state.inFlight.fetch_sub(1);
        return {};
    };

    InkingTaskQueue::instance().addTask(std::move(task));
}
