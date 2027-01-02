#pragma once

#include <audio/InkingAudio.h>

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

// 一段已加载声音的统一载荷；销毁顺序绝不能反：先毁 audio，再关 memStream，最后释放字节
struct AudioPayload {
    MIX_Audio* audio = nullptr;
    std::vector<std::uint8_t> ownedBytes;
    SDL_IOStream* memStream = nullptr;
    float durationSeconds = 0.0f;
    bool streaming = false;
};

// 一段已经加载好的声音；sounds 下标 + 1 = InkingSoundId
struct Sound {
    AudioPayload payload;
    std::string name;
    std::string cacheKey;
    InkingAudioLoadState state = InkingAudioLoadState::Loading;
};

// 一条 SE 轨道的记账
struct SeVoice {
    MIX_Track* track = nullptr;
    InkingSoundId sound = InkingInvalidSound;
    float volume = 1.0f;
    bool active = false;
    std::uint64_t serial = 0;
};

// 正在淡出的上一条 BGM（交叉淡入淡出靠它 + 当前 BGM 两条轨道）
struct FadingBgm {
    MIX_Track* track = nullptr;
    float gain = 1.0f;
    float fadePerSecond = 0.0f;
    bool active = false;
};

// 一条外部 PCM 流的记账（轨道随混音器销毁，stream 要自己销毁）
struct PcmStream {
    MIX_Track* track = nullptr;
    SDL_AudioStream* stream = nullptr;
    float volume = 1.0f;
    bool playing = false;
    int sampleRate = 0;
    int channels = 0;
};

inline constexpr int kSeTrackCount = 16;
inline constexpr int kPcmStreamCount = 4;
inline constexpr int kMaxConcurrentLoads = 2;

struct AudioState {
    std::atomic<MIX_Mixer*> mixer{nullptr};
    std::vector<Sound> sounds;

    MIX_Track* bgmTrack = nullptr;
    InkingSoundId bgmSound = InkingInvalidSound;
    float bgmVolume = 1.0f;
    float bgmGain = 1.0f;
    float bgmFadeTarget = 1.0f;
    float bgmFadePerSecond = 0.0f;
    bool bgmRequested = false;

    FadingBgm fading;
    std::vector<SeVoice> seVoices;
    std::uint64_t seSerial = 0;

    MIX_Track* voiceTrack = nullptr;
    InkingSoundId voiceSound = InkingInvalidSound;
    float voiceVolume = 1.0f;
    bool voiceRequested = false;

    bool hasPendingVoice = false;
    InkingSoundId pendingVoice = InkingInvalidSound;
    float pendingVoiceVolume = 1.0f;

    std::vector<PcmStream> pcmStreams;

    // 三个通道都要写满：少写一项值初始化会把 Voice 变成 0 且不报错（实测踩过的坑）
    float channelVolume[InkingAudioChannelCount] = {1.0f, 1.0f, 1.0f};
    float master = 1.0f;

    struct Request {
        InkingSoundId id = InkingInvalidSound;
        std::uint32_t assetId = 0;
        InkingAudioLoadMode mode = InkingAudioLoadMode::Auto;
    };
    std::vector<Request> waiting;
    std::atomic<std::uint32_t> inFlight{0};

    struct Completed {
        InkingSoundId id = InkingInvalidSound;
        AudioPayload payload;
        std::string displayName;
        std::uint64_t micros = 0;
        std::uint64_t generation = 0;
    };
    std::mutex doneMutex;
    std::vector<Completed> done;
    std::atomic<std::uint64_t> generation{0};

    bool hasPendingBgm = false;
    InkingSoundId pendingBgm = InkingInvalidSound;
    float pendingBgmFade = 0.0f;
    float pendingBgmVolume = 1.0f;

    InkingAudioStats stats;
};

// 函数内静态堆对象、故意永不析构：静态析构时窗口单例可能反向调 Shutdown，lock 已毁 mutex 会 terminate
AudioState& AudioStateInstance();

// 统一销毁：先 MIX_DestroyAudio，再 SDL_CloseIO，最后清字节；顺序绝不能反（先关流会让 mixer 读悬垂内存）
void AudioDestroyPayload(AudioPayload& payload);

const Sound* AudioFindSound(InkingSoundId id);
Sound* AudioMutableSound(InkingSoundId id);

// 把账本增益写进轨道（三级音量 + 淡入淡出统一落地）
void AudioApplyVolumes();

// 投递一个后台解码任务（并发上限 kMaxConcurrentLoads 由 Tick 把关）
void AudioQueueDecode(InkingSoundId id, std::uint32_t assetId, InkingAudioLoadMode mode);

// 唯一认识 InkingAssetManager 的桥接函数；音频层其余代码只拿纯字节
bool ReadAudioAsset(std::uint32_t assetId, std::vector<std::uint8_t>& outBytes,
                    std::string& outDisplayName, std::string& outError);

inline float AudioClamp01(float value) {
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

inline void AudioLogInfo(const std::string& message) {
    std::fprintf(stderr, "[InkingAudio] INFO %s\n", message.c_str());
}

inline void AudioLogWarn(const std::string& message) {
    std::fprintf(stderr, "[InkingAudio] WARN %s\n", message.c_str());
}

inline void AudioLogError(const std::string& message) {
    std::fprintf(stderr, "[InkingAudio] ERROR %s\n", message.c_str());
}
