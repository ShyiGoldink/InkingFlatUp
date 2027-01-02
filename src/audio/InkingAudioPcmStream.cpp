#include "InkingAudioState.h"

#include <string>

namespace {

constexpr float kPcmQueueTargetSeconds = 0.25f;

std::size_t PcmQueueTargetBytes(const PcmStream& slot) {
    const std::size_t bytesPerFrame =
        static_cast<std::size_t>(slot.channels) * sizeof(std::int16_t);
    const float frames =
        static_cast<float>(slot.sampleRate) * kPcmQueueTargetSeconds;
    return static_cast<std::size_t>(frames) * bytesPerFrame;
}

PcmStream* ActivePcmSlot(InkingPcmStreamId id) {
    AudioState& audio = AudioStateInstance();
    if (id == InkingInvalidPcmStream) {
        return nullptr;
    }
    const std::size_t index = static_cast<std::size_t>(id) - 1u;
    if (index >= audio.pcmStreams.size()) {
        return nullptr;
    }
    PcmStream& slot = audio.pcmStreams[index];
    return slot.stream != nullptr ? &slot : nullptr;
}

}  // namespace

InkingPcmStreamId InkingAudioOpenPcmStream(int sampleRate, int channels) {
    AudioState& audio = AudioStateInstance();
    MIX_Mixer* mixer = audio.mixer.load();
    if (mixer == nullptr || sampleRate <= 0 || channels <= 0 || channels > 2) {
        return InkingInvalidPcmStream;
    }
    for (std::size_t i = 0; i < audio.pcmStreams.size(); ++i) {
        PcmStream& slot = audio.pcmStreams[i];
        if (slot.stream != nullptr || slot.track == nullptr) {
            continue;
        }
        SDL_AudioSpec device{};
        if (!MIX_GetMixerFormat(mixer, &device)) {
            device.format = SDL_AUDIO_S16;
            device.channels = 2;
            device.freq = 48000;
        }
        SDL_AudioSpec source{};
        source.format = SDL_AUDIO_S16;
        source.channels = channels;
        source.freq = sampleRate;

        SDL_AudioStream* stream = SDL_CreateAudioStream(&source, &device);
        if (stream == nullptr) {
            AudioLogError(std::string("建 PCM 流失败：") + SDL_GetError());
            return InkingInvalidPcmStream;
        }
        if (!MIX_SetTrackAudioStream(slot.track, stream)) {
            AudioLogError(std::string("把 PCM 流挂上轨道失败：") + SDL_GetError());
            SDL_DestroyAudioStream(stream);
            return InkingInvalidPcmStream;
        }
        slot.stream = stream;
        slot.volume = 1.0f;
        slot.sampleRate = sampleRate;
        slot.channels = channels;

        MIX_SetTrackGain(
            slot.track,
            audio.channelVolume[static_cast<int>(InkingAudioChannel::Voice)]);
        // PCM 流是按需供给的：队列被抽干时（启动未追上、主线程切全屏/最大化卡顿超过缓冲）
        // 轨道不能按默认语义（halt_when_exhausted=true）永久停播，否则之后位置冻结、
        // 新推入的数据再也不会被消费。关掉它：空了只是暂时不出声，数据到了自动续播。
        SDL_PropertiesID playProps = SDL_CreateProperties();
        if (playProps != 0) {
            SDL_SetBooleanProperty(playProps,
                                   MIX_PROP_PLAY_HALT_WHEN_EXHAUSTED_BOOLEAN, false);
        }
        const bool playOk = MIX_PlayTrack(slot.track, playProps);
        if (playProps != 0) {
            SDL_DestroyProperties(playProps);
        }
        if (playOk) {
            MIX_PauseTrack(slot.track);
        } else {
            AudioLogWarn(std::string("PCM 流轨道起播失败：") + SDL_GetError());
        }
        slot.playing = false;
        return static_cast<InkingPcmStreamId>(i + 1u);
    }
    AudioLogWarn("PCM 流池满了（最多 " + std::to_string(kPcmStreamCount) + " 条）");
    return InkingInvalidPcmStream;
}

std::size_t InkingAudioPushPcm(InkingPcmStreamId id, const void* data, std::size_t bytes) {
    PcmStream* slot = ActivePcmSlot(id);
    if (slot == nullptr || data == nullptr || bytes == 0u) {
        return bytes;
    }
    const std::size_t target = PcmQueueTargetBytes(*slot);
    const int queuedRaw = SDL_GetAudioStreamQueued(slot->stream);
    const std::size_t queued =
        queuedRaw > 0 ? static_cast<std::size_t>(queuedRaw) : 0u;
    if (queued >= target) {
        return bytes;
    }
    const std::size_t room = target - queued;
    const std::size_t take = bytes < room ? bytes : room;
    if (!SDL_PutAudioStreamData(slot->stream, data, static_cast<int>(take))) {
        return bytes;
    }
    return bytes - take;
}

bool InkingAudioPcmStreamWantsData(InkingPcmStreamId id) {
    PcmStream* slot = ActivePcmSlot(id);
    if (slot == nullptr) {
        return false;
    }
    const int queuedRaw = SDL_GetAudioStreamQueued(slot->stream);
    const std::size_t queued =
        queuedRaw > 0 ? static_cast<std::size_t>(queuedRaw) : 0u;
    return queued < PcmQueueTargetBytes(*slot);
}

void InkingAudioSetPcmStreamPlaying(InkingPcmStreamId id, bool playing) {
    PcmStream* slot = ActivePcmSlot(id);
    if (slot == nullptr || slot->playing == playing) {
        return;
    }
    if (playing) {
        MIX_ResumeTrack(slot->track);
    } else {
        MIX_PauseTrack(slot->track);
    }
    slot->playing = playing;
}

float InkingAudioPcmStreamPositionSeconds(InkingPcmStreamId id) {
    PcmStream* slot = ActivePcmSlot(id);
    if (slot == nullptr) {
        return 0.0f;
    }
    // MIX_GetTrackPlaybackPosition 返回采样帧不是毫秒，必须经 MIX_TrackFramesToMS 换算
    const Sint64 frames = MIX_GetTrackPlaybackPosition(slot->track);
    if (frames <= 0) {
        return 0.0f;
    }
    const Sint64 ms = MIX_TrackFramesToMS(slot->track, frames);
    return ms > 0 ? static_cast<float>(ms) / 1000.0f : 0.0f;
}

void InkingAudioSetPcmStreamVolume(InkingPcmStreamId id, float volume) {
    PcmStream* slot = ActivePcmSlot(id);
    if (slot == nullptr) {
        return;
    }
    slot->volume = AudioClamp01(volume);
    AudioState& audio = AudioStateInstance();
    MIX_SetTrackGain(
        slot->track,
        audio.channelVolume[static_cast<int>(InkingAudioChannel::Voice)] * slot->volume);
}

float InkingAudioPcmStreamVolume(InkingPcmStreamId id) {
    PcmStream* slot = ActivePcmSlot(id);
    return slot != nullptr ? slot->volume : 0.0f;
}

void InkingAudioClosePcmStream(InkingPcmStreamId id) {
    PcmStream* slot = ActivePcmSlot(id);
    if (slot == nullptr) {
        return;
    }
    // 先解绑再销毁：stream 要有效到轨道不再需要它，反过来就是 use-after-free
    MIX_SetTrackAudioStream(slot->track, nullptr);
    MIX_StopTrack(slot->track, 0);
    SDL_DestroyAudioStream(slot->stream);
    slot->stream = nullptr;
    slot->volume = 1.0f;
    slot->playing = false;
    slot->sampleRate = 0;
    slot->channels = 0;
}

std::uint32_t InkingAudioPcmStreamCount() {
    AudioState& audio = AudioStateInstance();
    std::uint32_t count = 0;
    for (const PcmStream& slot : audio.pcmStreams) {
        if (slot.stream != nullptr) {
            ++count;
        }
    }
    return count;
}
