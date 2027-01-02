#pragma once

#include "InkingPcmSink.h"
#include "InkingVideoDecoder.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// 主线程取走的待上屏帧
struct InkingVideoPresentFrame {
    std::vector<std::uint8_t> bgra;
    double ptsSeconds = 0.0;
    int width = 0;
    int height = 0;
};

// 播放内核（非 Widget、纯标准库）：解码器只在 worker 线程动，PCM 汇只在主线程动
class InkingVideoPlayer {
public:
    InkingVideoPlayer();
    // 测试注入：假解码器 / 假 PCM 汇
    InkingVideoPlayer(std::unique_ptr<InkingVideoDecoder> decoder,
                      std::unique_ptr<InkingPcmSink> sink);
    ~InkingVideoPlayer();

    InkingVideoPlayer(const InkingVideoPlayer&) = delete;
    InkingVideoPlayer& operator=(const InkingVideoPlayer&) = delete;

    // 主线程命令
    bool OpenBytes(std::vector<std::uint8_t> bytes, bool autoplay);
    void CloseSource();
    void Play();
    void Pause();
    void Stop();
    void Seek(double seconds);
    void SetLoop(bool loop);
    void SetVolume(float volume);
    void SetMuted(bool muted);

    // 每帧推进：音频泵 + 主时钟 + 选帧追帧 + 播完判定
    void Tick(double deltaSeconds);
    // 取走该上屏的新帧（有返回 true）
    bool TakePresentFrame(InkingVideoPresentFrame& out);

    bool IsOpened() const;
    bool IsPlaying() const;
    bool IsFinished() const;
    bool IsAtEnd() const;
    bool HasAudioTrack() const;
    bool ConsumeOpenedFlag();
    bool ConsumeFinishedFlag();
    double GetPositionSeconds() const;
    double GetDurationSeconds() const;
    int GetVideoWidth() const;
    int GetVideoHeight() const;
    std::string GetLastError() const;
    std::uint32_t GetDecodedFrameCount() const;
    std::uint32_t GetPresentedFrameCount() const;
    std::uint32_t GetDroppedFrameCount() const;

private:
    struct QueuedFrame {
        InkingDecodedVideoFrame frame;
        std::uint64_t generation = 0;
    };
    struct QueuedAudio {
        InkingDecodedAudioChunk chunk;
    };

    void WorkerLoop();
    void ApplyPendingOpen(std::unique_lock<std::mutex>& lock);
    // 主线程就地换代次：清队列 + 递增代次 + 记 seek 请求（让旧帧立刻全部失格）
    void PostSeekLocked(double seconds);

    std::unique_ptr<InkingVideoDecoder> _decoder;
    std::unique_ptr<InkingPcmSink> _sink;
    // 片源压缩字节：只有 worker 碰（解码器持有它的指针，活到 Close）
    std::vector<std::uint8_t> _sourceBytes;

    mutable std::mutex _mutex;
    std::condition_variable _room;

    // 命令与共享状态（_mutex 保护）
    std::vector<std::uint8_t> _pendingBytes;
    bool _hasPendingOpen = false;
    bool _pendingAutoplay = false;
    bool _closeRequested = false;
    bool _hasPendingSeek = false;
    double _pendingSeekSeconds = 0.0;
    bool _loop = false;
    float _volume = 1.0f;
    bool _muted = false;
    bool _opened = false;
    bool _playing = false;
    bool _finished = false;
    bool _hasAudio = false;
    bool _sinkNeedsRebuild = false;
    double _duration = 0.0;
    int _videoWidth = 0;
    int _videoHeight = 0;
    std::string _lastError;
    bool _openedFlag = false;
    bool _finishedFlag = false;
    double _position = 0.0;
    double _clockBase = 0.0;
    bool _clockStarted = false;
    std::deque<QueuedFrame> _frames;
    std::deque<QueuedAudio> _audio;
    std::size_t _audioBytes = 0;
    InkingVideoPresentFrame _present;
    bool _hasPresent = false;
    std::uint32_t _presented = 0;
    std::uint32_t _dropped = 0;

    std::thread _worker;
    std::atomic<bool> _quit{false};
    std::atomic<bool> _atEnd{false};
    std::atomic<bool> _loopReset{false};
    std::atomic<std::uint32_t> _decoded{0};
    std::atomic<std::uint64_t> _seekGeneration{0};
};
