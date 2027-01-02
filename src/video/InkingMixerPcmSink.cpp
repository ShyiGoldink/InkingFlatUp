#include "InkingPcmSink.h"

#include <audio/InkingAudio.h>

namespace {

// 默认 PCM 汇：一对一转发音频层的外部 PCM 流接口（src/video 下唯一 include 音频头的文件）
class InkingMixerPcmSink final : public InkingPcmSink {
public:
    ~InkingMixerPcmSink() override { Close(); }

    bool Open(int sampleRate, int channels) override {
        Close();
        _id = InkingAudioOpenPcmStream(sampleRate, channels);
        return _id != InkingInvalidPcmStream;
    }

    void Close() override {
        if (_id != InkingInvalidPcmStream) {
            InkingAudioClosePcmStream(_id);
            _id = InkingInvalidPcmStream;
        }
    }

    std::size_t Push(const void* data, std::size_t bytes) override {
        if (_id == InkingInvalidPcmStream) {
            return bytes;
        }
        return InkingAudioPushPcm(_id, data, bytes);
    }

    bool WantsData() override {
        return _id != InkingInvalidPcmStream && InkingAudioPcmStreamWantsData(_id);
    }

    void SetPlaying(bool playing) override {
        if (_id != InkingInvalidPcmStream) {
            InkingAudioSetPcmStreamPlaying(_id, playing);
        }
    }

    float PositionSeconds() override {
        return _id != InkingInvalidPcmStream
                   ? InkingAudioPcmStreamPositionSeconds(_id)
                   : 0.0f;
    }

    void SetVolume(float volume) override {
        if (_id != InkingInvalidPcmStream) {
            InkingAudioSetPcmStreamVolume(_id, volume);
        }
    }

    bool IsValid() const override { return _id != InkingInvalidPcmStream; }

private:
    InkingPcmStreamId _id = InkingInvalidPcmStream;
};

}  // namespace

std::unique_ptr<InkingPcmSink> InkingCreateDefaultPcmSink() {
    return std::make_unique<InkingMixerPcmSink>();
}
