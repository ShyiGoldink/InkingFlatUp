#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// 一帧已解码的视频画面：BGRA 逐像素排布，行宽 width * 4（配 SDL_PIXELFORMAT_ARGB8888 流式纹理）
struct InkingDecodedVideoFrame {
    double ptsSeconds = 0.0;
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> bgra;
};

// 一段已解码并重采样好的音频：S16 交错 / 48kHz / 立体声
struct InkingDecodedAudioChunk {
    double ptsSeconds = 0.0;
    std::vector<std::uint8_t> s16Bytes;
};

// 一次 Step 的产出
enum class InkingDecodeStepResult : std::uint8_t {
    Video = 0,
    Audio,
    Idle,
    EndOfStream,
    Error,
};

// 解码器纯接口：所有方法只在播放内核的 worker 线程调用；字节缓冲由调用方持有，活到 Close() 返回后
class InkingVideoDecoder {
public:
    virtual ~InkingVideoDecoder();

    InkingVideoDecoder(const InkingVideoDecoder&) = delete;
    InkingVideoDecoder& operator=(const InkingVideoDecoder&) = delete;

    // 同步打开（返回前时长 / 尺寸 / 音轨已可知）；data 活到 Close() 返回后
    virtual bool Open(const std::uint8_t* data, std::size_t size, std::string& err) = 0;
    // 关闭并释放全部解码资源；幂等
    virtual void Close() = 0;
    // seek 到某秒（容器级）；失败写 err 返回 false
    virtual bool Seek(double seconds) = 0;
    // 解一小步：一次产出一个视频帧或一段音频，队列空产出时在内部继续读包
    virtual InkingDecodeStepResult Step(InkingDecodedVideoFrame& outFrame,
                                        InkingDecodedAudioChunk& outAudio,
                                        std::string& err) = 0;

    virtual double DurationSeconds() const = 0;
    virtual int VideoWidth() const = 0;
    virtual int VideoHeight() const = 0;
    virtual bool HasAudioTrack() const = 0;

protected:
    InkingVideoDecoder() = default;
};

// 工厂：接了 FFmpeg 返回真解码器；没接返回一个 Open 必失败并写明原因的空档实现
std::unique_ptr<InkingVideoDecoder> InkingCreateVideoDecoder();
