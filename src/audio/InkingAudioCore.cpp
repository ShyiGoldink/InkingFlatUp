#include "InkingAudioState.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>
#include <utility>
#include <vector>

AudioState& AudioStateInstance() {
    static AudioState* instance = new AudioState();
    return *instance;
}

void AudioDestroyPayload(AudioPayload& payload) {
    if (payload.audio != nullptr) {
        MIX_DestroyAudio(payload.audio);
        payload.audio = nullptr;
    }
    if (payload.memStream != nullptr) {
        SDL_CloseIO(payload.memStream);
        payload.memStream = nullptr;
    }
    payload.ownedBytes.clear();
    payload.ownedBytes.shrink_to_fit();
    payload.durationSeconds = 0.0f;
    payload.streaming = false;
}

const Sound* AudioFindSound(InkingSoundId id) {
    AudioState& audio = AudioStateInstance();
    if (id == InkingInvalidSound || id > audio.sounds.size()) {
        return nullptr;
    }
    return &audio.sounds[id - 1];
}

Sound* AudioMutableSound(InkingSoundId id) {
    AudioState& audio = AudioStateInstance();
    if (id == InkingInvalidSound || id > audio.sounds.size()) {
        return nullptr;
    }
    return &audio.sounds[id - 1];
}

void AudioApplyVolumes() {
    AudioState& audio = AudioStateInstance();
    MIX_Mixer* mixer = audio.mixer.load();
    if (mixer == nullptr) {
        return;
    }
    MIX_SetMixerGain(mixer, audio.master);

    const float bgmChannel =
        audio.channelVolume[static_cast<int>(InkingAudioChannel::Bgm)];
    if (audio.bgmTrack != nullptr) {
        MIX_SetTrackGain(audio.bgmTrack,
                         bgmChannel * audio.bgmVolume * audio.bgmGain);
    }
    if (audio.fading.active && audio.fading.track != nullptr) {
        MIX_SetTrackGain(audio.fading.track, bgmChannel * audio.fading.gain);
    }
    const float seChannel =
        audio.channelVolume[static_cast<int>(InkingAudioChannel::Se)];
    for (SeVoice& voice : audio.seVoices) {
        if (voice.active && voice.track != nullptr) {
            MIX_SetTrackGain(voice.track, seChannel * voice.volume);
        }
    }
    const float voiceChannel =
        audio.channelVolume[static_cast<int>(InkingAudioChannel::Voice)];
    if (audio.voiceTrack != nullptr && audio.voiceRequested) {
        MIX_SetTrackGain(audio.voiceTrack, voiceChannel * audio.voiceVolume);
    }
    for (PcmStream& slot : audio.pcmStreams) {
        if (slot.track != nullptr && slot.stream != nullptr) {
            MIX_SetTrackGain(slot.track, voiceChannel * slot.volume);
        }
    }
}

bool InkingAudioInit() {
    AudioState& audio = AudioStateInstance();
    if (audio.mixer.load() != nullptr) {
        return true;
    }
    if (!MIX_Init()) {
        AudioLogError(std::string("MIX_Init 失败：") + SDL_GetError());
        return false;
    }
    MIX_Mixer* mixer =
        MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (mixer == nullptr) {
        AudioLogError(std::string("建混音器失败：") + SDL_GetError());
        MIX_Quit();
        return false;
    }
    audio.mixer.store(mixer);

    audio.bgmTrack = MIX_CreateTrack(mixer);
    audio.fading.track = MIX_CreateTrack(mixer);
    audio.voiceTrack = MIX_CreateTrack(mixer);
    audio.seVoices.clear();
    audio.seVoices.resize(kSeTrackCount);
    for (SeVoice& voice : audio.seVoices) {
        voice.track = MIX_CreateTrack(mixer);
        voice.active = false;
    }
    audio.pcmStreams.clear();
    audio.pcmStreams.resize(kPcmStreamCount);
    for (PcmStream& slot : audio.pcmStreams) {
        slot.track = MIX_CreateTrack(mixer);
    }
    MIX_SetMixerGain(mixer, audio.master);

    audio.stats.ready = true;
    audio.stats.decoderCount = static_cast<std::uint32_t>(MIX_GetNumAudioDecoders());
    audio.stats.masterVolume = audio.master;

    AudioLogInfo("混音器起来了：解码器 " + std::to_string(audio.stats.decoderCount)
                 + " 个（" + InkingAudioDecoderName(0) + " …），轨道 "
                 + std::to_string(kSeTrackCount + 3) + " 条");
    return true;
}

void InkingAudioShutdown() {
    AudioState& audio = AudioStateInstance();
    audio.waiting.clear();
    audio.generation.fetch_add(1);

    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
    while (audio.inFlight.load() > 0
           && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    {
        std::lock_guard<std::mutex> lock(audio.doneMutex);
        for (AudioState::Completed& completed : audio.done) {
            AudioDestroyPayload(completed.payload);
        }
        audio.done.clear();
    }
    for (PcmStream& slot : audio.pcmStreams) {
        if (slot.stream == nullptr) {
            continue;
        }
        if (slot.track != nullptr) {
            MIX_SetTrackAudioStream(slot.track, nullptr);
            MIX_StopTrack(slot.track, 0);
        }
        SDL_DestroyAudioStream(slot.stream);
        slot.stream = nullptr;
    }
    audio.pcmStreams.clear();

    MIX_Mixer* mixer = audio.mixer.exchange(nullptr);
    if (mixer != nullptr) {
        for (Sound& sound : audio.sounds) {
            AudioDestroyPayload(sound.payload);
        }
        MIX_DestroyMixer(mixer);
        MIX_Quit();
    }
    audio.sounds.clear();
    audio.seVoices.clear();
    audio.bgmTrack = nullptr;
    audio.fading = FadingBgm{};
    audio.bgmSound = InkingInvalidSound;
    audio.bgmRequested = false;
    audio.bgmGain = 0.0f;
    audio.bgmVolume = 0.0f;
    audio.hasPendingBgm = false;
    audio.pendingBgm = InkingInvalidSound;
    audio.voiceTrack = nullptr;
    audio.voiceSound = InkingInvalidSound;
    audio.voiceVolume = 1.0f;
    audio.voiceRequested = false;
    audio.hasPendingVoice = false;
    audio.pendingVoice = InkingInvalidSound;
    audio.stats = InkingAudioStats{};
}

bool InkingAudioReady() {
    return AudioStateInstance().mixer.load() != nullptr;
}

InkingAudioStats InkingAudioStatsSnapshot() {
    AudioState& audio = AudioStateInstance();
    audio.stats.masterVolume = audio.master;
    audio.stats.soundsResident = static_cast<std::uint32_t>(audio.sounds.size());
    audio.stats.loadsPending = audio.inFlight.load()
        + static_cast<std::uint32_t>(audio.waiting.size());

    std::uint32_t tracks = 0;
    if (audio.bgmRequested && audio.bgmTrack != nullptr
        && MIX_TrackPlaying(audio.bgmTrack)) {
        ++tracks;
    }
    if (audio.fading.active && audio.fading.track != nullptr
        && MIX_TrackPlaying(audio.fading.track)) {
        ++tracks;
    }
    for (const SeVoice& voice : audio.seVoices) {
        if (voice.active) {
            ++tracks;
        }
    }
    if (audio.voiceRequested && audio.voiceTrack != nullptr
        && MIX_TrackPlaying(audio.voiceTrack)) {
        ++tracks;
    }
    audio.stats.tracksActive = tracks;
    return audio.stats;
}

std::string InkingAudioDecoderName(int index) {
    if (index < 0) {
        return {};
    }
    const char* name = MIX_GetAudioDecoder(index);
    return name != nullptr ? std::string(name) : std::string{};
}

void InkingAudioSetMasterVolume(float volume) {
    AudioStateInstance().master = AudioClamp01(volume);
    AudioApplyVolumes();
}

float InkingAudioMasterVolume() { return AudioStateInstance().master; }

void InkingAudioSetChannelVolume(InkingAudioChannel channel, float volume) {
    const int index = static_cast<int>(channel);
    if (index < 0 || index >= InkingAudioChannelCount) {
        return;
    }
    AudioStateInstance().channelVolume[index] = AudioClamp01(volume);
    AudioApplyVolumes();
}

float InkingAudioChannelVolume(InkingAudioChannel channel) {
    const int index = static_cast<int>(channel);
    if (index < 0 || index >= InkingAudioChannelCount) {
        return 0.0f;
    }
    return AudioStateInstance().channelVolume[index];
}

void InkingAudioTick(float deltaSeconds) {
    AudioState& audio = AudioStateInstance();
    if (audio.mixer.load() == nullptr) {
        return;
    }
    if (deltaSeconds < 0.0f) {
        deltaSeconds = 0.0f;
    }

    bool volumesDirty = false;
    {
        std::vector<AudioState::Completed> finished;
        {
            std::lock_guard<std::mutex> lock(audio.doneMutex);
            finished.swap(audio.done);
        }
        for (AudioState::Completed& completed : finished) {
            ++audio.stats.loadsCompleted;
            audio.stats.decodeMicrosTotal += completed.micros;

            Sound* slot = AudioMutableSound(completed.id);
            if (slot == nullptr || completed.generation != audio.generation.load()) {
                AudioDestroyPayload(completed.payload);
                continue;
            }
            if (completed.payload.audio == nullptr) {
                slot->state = InkingAudioLoadState::Failed;
                ++audio.stats.loadFailures;
                AudioLogWarn("异步加载失败：" + slot->name);
                continue;
            }
            slot->payload = std::move(completed.payload);
            if (!completed.displayName.empty()) {
                slot->name = completed.displayName;
            }
            slot->state = InkingAudioLoadState::Ready;
            ++audio.stats.loads;
        }
    }

    while (audio.inFlight.load() < kMaxConcurrentLoads && !audio.waiting.empty()) {
        AudioState::Request request = audio.waiting.front();
        audio.waiting.erase(audio.waiting.begin());
        AudioQueueDecode(request.id, request.assetId, request.mode);
    }

    if (audio.bgmFadePerSecond != 0.0f) {
        if (audio.bgmGain < audio.bgmFadeTarget) {
            audio.bgmGain = std::min(audio.bgmFadeTarget,
                                     audio.bgmGain + audio.bgmFadePerSecond * deltaSeconds);
        } else if (audio.bgmGain > audio.bgmFadeTarget) {
            audio.bgmGain = std::max(audio.bgmFadeTarget,
                                     audio.bgmGain - audio.bgmFadePerSecond * deltaSeconds);
        }
        if (audio.bgmGain == audio.bgmFadeTarget) {
            audio.bgmFadePerSecond = 0.0f;
        }
        volumesDirty = true;
    }
    if (audio.fading.active) {
        audio.fading.gain -= audio.fading.fadePerSecond * deltaSeconds;
        if (audio.fading.gain <= 0.0f) {
            audio.fading.gain = 0.0f;
            if (audio.fading.track != nullptr) {
                MIX_StopTrack(audio.fading.track, 0);
            }
            audio.fading.active = false;
        }
        volumesDirty = true;
    }

    for (SeVoice& voice : audio.seVoices) {
        if (!voice.active) {
            continue;
        }
        if (voice.track == nullptr || !MIX_TrackPlaying(voice.track)) {
            voice.active = false;
            voice.sound = InkingInvalidSound;
        }
    }

    if (audio.hasPendingBgm) {
        if (InkingAudioIsReady(audio.pendingBgm)) {
            const InkingSoundId id = audio.pendingBgm;
            const float fade = audio.pendingBgmFade;
            const float volume = audio.pendingBgmVolume;
            audio.hasPendingBgm = false;
            audio.pendingBgm = InkingInvalidSound;
            InkingAudioPlayBgm(id, fade, volume);
        } else if (InkingAudioLoadStateOf(audio.pendingBgm) != InkingAudioLoadState::Loading) {
            audio.hasPendingBgm = false;
            audio.pendingBgm = InkingInvalidSound;
        }
    }

    if (audio.hasPendingVoice) {
        if (InkingAudioIsReady(audio.pendingVoice)) {
            const InkingSoundId id = audio.pendingVoice;
            const float volume = audio.pendingVoiceVolume;
            audio.hasPendingVoice = false;
            audio.pendingVoice = InkingInvalidSound;
            InkingAudioPlayVoice(id, volume);
        } else if (InkingAudioLoadStateOf(audio.pendingVoice) != InkingAudioLoadState::Loading) {
            audio.hasPendingVoice = false;
            audio.pendingVoice = InkingInvalidSound;
        }
    }

    if (volumesDirty) {
        AudioApplyVolumes();
    }
}
