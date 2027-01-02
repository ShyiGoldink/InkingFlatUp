#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// PCM 汇纯窄接口：播放内核只通过它把解码好的音频送出去；全部方法只在主线程调
class InkingPcmSink {
public:
    virtual ~InkingPcmSink();

    InkingPcmSink(const InkingPcmSink&) = delete;
    InkingPcmSink& operator=(const InkingPcmSink&) = delete;

    // 打开（源格式固定按 48kHz / 立体声 S16 喂）；失败返回 false
    virtual bool Open(int sampleRate, int channels) = 0;
    // 关闭；幂等
    virtual void Close() = 0;
    // 推一段 S16 交错音频，返回没吃下的字节数（0 = 全吃下，>0 = 缓冲满，留下次）
    virtual std::size_t Push(const void* data, std::size_t bytes) = 0;
    // 现在还想不想要数据
    virtual bool WantsData() = 0;
    virtual void SetPlaying(bool playing) = 0;
    // 已播位置（秒）——音画同步主时钟
    virtual float PositionSeconds() = 0;
    virtual void SetVolume(float volume) = 0;
    // 当前是否可用（已打开）
    virtual bool IsValid() const = 0;

protected:
    InkingPcmSink() = default;
};

// 默认工厂：SDL3_mixer 轨道实现（经音频层 PCM 流接口）
std::unique_ptr<InkingPcmSink> InkingCreateDefaultPcmSink();
