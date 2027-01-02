#include "InkingVideoDecoder.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <utility>

#if defined(INK_HAS_FFMPEG)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/rational.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#endif

namespace {

#if defined(INK_HAS_FFMPEG)

constexpr std::size_t kAvioBufferSize = 64 * 1024;
constexpr int kAudioOutputRate = 48000;
constexpr int kAudioOutputChannels = 2;

// 内存 AVIO 的游标：指向调用方持有的字节缓冲，解码器不拥有它
struct AvioSource {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t pos = 0;
};

int AvioRead(void* opaque, std::uint8_t* buffer, int bufferSize) {
    AvioSource* source = static_cast<AvioSource*>(opaque);
    if (source == nullptr || source->pos >= source->size) {
        return AVERROR_EOF;
    }
    const std::size_t remaining = source->size - source->pos;
    const int take = static_cast<std::size_t>(bufferSize) < remaining
                         ? bufferSize
                         : static_cast<int>(remaining);
    std::memcpy(buffer, source->data + source->pos, static_cast<std::size_t>(take));
    source->pos += static_cast<std::size_t>(take);
    return take;
}

int64_t AvioSeek(void* opaque, int64_t offset, int whence) {
    AvioSource* source = static_cast<AvioSource*>(opaque);
    if (source == nullptr) {
        return AVERROR(EINVAL);
    }
    if ((whence & AVSEEK_SIZE) != 0) {
        return static_cast<int64_t>(source->size);
    }
    int64_t target = 0;
    switch (whence & ~AVSEEK_FORCE) {
        case SEEK_SET:
            target = offset;
            break;
        case SEEK_CUR:
            target = static_cast<int64_t>(source->pos) + offset;
            break;
        case SEEK_END:
            target = static_cast<int64_t>(source->size) + offset;
            break;
        default:
            return AVERROR(EINVAL);
    }
    if (target < 0) {
        return AVERROR(EINVAL);
    }
    source->pos = static_cast<std::size_t>(
        std::min<int64_t>(target, static_cast<int64_t>(source->size)));
    return static_cast<int64_t>(source->pos);
}

class InkingFFmpegDecoder final : public InkingVideoDecoder {
public:
    InkingFFmpegDecoder() = default;
    ~InkingFFmpegDecoder() override { Close(); }

    bool Open(const std::uint8_t* data, std::size_t size, std::string& err) override;
    void Close() override;
    bool Seek(double seconds) override;
    InkingDecodeStepResult Step(InkingDecodedVideoFrame& outFrame,
                                InkingDecodedAudioChunk& outAudio,
                                std::string& err) override;

    double DurationSeconds() const override { return _duration; }
    int VideoWidth() const override { return _videoWidth; }
    int VideoHeight() const override { return _videoHeight; }
    bool HasAudioTrack() const override { return _audioStream >= 0; }

private:
    bool OpenCodecs(AVFormatContext* context, std::string& err);
    bool SetupAvio(const std::uint8_t* data, std::size_t size, std::string& err);
    void ReleaseAvio();
    InkingDecodeStepResult DecodePacket(AVPacket* packet, std::string& err);

    AvioSource _source{};
    std::uint8_t* _avioBuffer = nullptr;
    AVIOContext* _avio = nullptr;
    AVFormatContext* _format = nullptr;
    AVCodecContext* _videoCodec = nullptr;
    AVCodecContext* _audioCodec = nullptr;
    SwsContext* _scaler = nullptr;
    SwrContext* _resampler = nullptr;
    int _scalerWidth = 0;
    int _scalerHeight = 0;
    int _videoStream = -1;
    int _audioStream = -1;
    AVRational _videoTimeBase{1, 1000};
    double _duration = 0.0;
    int _videoWidth = 0;
    int _videoHeight = 0;
    std::deque<InkingDecodedVideoFrame> _pendingVideo;
    std::deque<InkingDecodedAudioChunk> _pendingAudio;
};

bool InkingFFmpegDecoder::SetupAvio(const std::uint8_t* data, std::size_t size,
                                    std::string& err) {
    _source.data = data;
    _source.size = size;
    _source.pos = 0;
    _avioBuffer = static_cast<std::uint8_t*>(av_malloc(kAvioBufferSize));
    if (_avioBuffer == nullptr) {
        err = "AVIO 缓冲分配失败";
        return false;
    }
    _avio = avio_alloc_context(_avioBuffer, static_cast<int>(kAvioBufferSize), 0,
                               &_source, AvioRead, nullptr, AvioSeek);
    if (_avio == nullptr) {
        err = "AVIO 上下文创建失败";
        ReleaseAvio();
        return false;
    }
    _format = avformat_alloc_context();
    if (_format == nullptr) {
        err = "封装上下文分配失败";
        ReleaseAvio();
        return false;
    }
    // 自定义 pb 必须显式声明；pb 与缓冲不归 avformat_close_input 释放
    _format->pb = _avio;
    _format->flags |= AVFMT_FLAG_CUSTOM_IO;
    return true;
}

// 释放顺序写死：avformat_close_input → av_freep(pb->buffer) → avio_context_free；
// 先 free 缓冲再关封装会让 FFmpeg 在关闭过程中读悬垂内存
void InkingFFmpegDecoder::ReleaseAvio() {
    if (_format != nullptr) {
        avformat_close_input(&_format);
        _format = nullptr;
    }
    if (_avio != nullptr) {
        av_freep(&_avio->buffer);
        avio_context_free(&_avio);
        _avio = nullptr;
    }
    _avioBuffer = nullptr;
    _source = AvioSource{};
}

bool InkingFFmpegDecoder::OpenCodecs(AVFormatContext* context, std::string& err) {
    if (avformat_find_stream_info(context, nullptr) < 0) {
        err = "读不出流信息（文件坏了或不是媒体文件）";
        return false;
    }
    const AVCodec* videoCodec = nullptr;
    _videoStream = av_find_best_stream(context, AVMEDIA_TYPE_VIDEO, -1, -1,
                                       &videoCodec, 0);
    if (_videoStream < 0 || videoCodec == nullptr) {
        err = "没有可解的视频流";
        return false;
    }
    _videoCodec = avcodec_alloc_context3(videoCodec);
    if (_videoCodec == nullptr) {
        err = "视频解码器分配失败";
        return false;
    }
    avcodec_parameters_to_context(_videoCodec, context->streams[_videoStream]->codecpar);
    if (avcodec_open2(_videoCodec, videoCodec, nullptr) < 0) {
        err = "视频解码器打不开";
        return false;
    }
    _videoTimeBase = context->streams[_videoStream]->time_base;
    _videoWidth = _videoCodec->width;
    _videoHeight = _videoCodec->height;

    _audioStream = av_find_best_stream(context, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (_audioStream >= 0) {
        const AVCodec* audioCodec =
            avcodec_find_decoder(context->streams[_audioStream]->codecpar->codec_id);
        if (audioCodec == nullptr) {
            _audioStream = -1;
        } else {
            _audioCodec = avcodec_alloc_context3(audioCodec);
            if (_audioCodec == nullptr) {
                _audioStream = -1;
            } else {
                avcodec_parameters_to_context(
                    _audioCodec, context->streams[_audioStream]->codecpar);
                if (avcodec_open2(_audioCodec, audioCodec, nullptr) < 0) {
                    avcodec_free_context(&_audioCodec);
                    _audioStream = -1;
                }
            }
        }
    }

    if (context->duration > 0) {
        _duration = static_cast<double>(context->duration) / static_cast<double>(AV_TIME_BASE);
    }
    return true;
}

bool InkingFFmpegDecoder::Open(const std::uint8_t* data, std::size_t size, std::string& err) {
    Close();
    if (data == nullptr || size == 0) {
        err = "字节缓冲为空";
        return false;
    }
    if (!SetupAvio(data, size, err)) {
        return false;
    }
    if (avformat_open_input(&_format, nullptr, nullptr, nullptr) < 0) {
        err = "打不开视频（格式不认识 / 内容坏了）";
        ReleaseAvio();
        return false;
    }
    if (!OpenCodecs(_format, err)) {
        Close();
        return false;
    }
    return true;
}

void InkingFFmpegDecoder::Close() {
    if (_resampler != nullptr) {
        swr_free(&_resampler);
    }
    if (_scaler != nullptr) {
        sws_freeContext(_scaler);
        _scaler = nullptr;
    }
    _scalerWidth = 0;
    _scalerHeight = 0;
    if (_audioCodec != nullptr) {
        avcodec_free_context(&_audioCodec);
    }
    if (_videoCodec != nullptr) {
        avcodec_free_context(&_videoCodec);
    }
    ReleaseAvio();
    _pendingVideo.clear();
    _pendingAudio.clear();
    _videoStream = -1;
    _audioStream = -1;
    _duration = 0.0;
    _videoWidth = 0;
    _videoHeight = 0;
}

bool InkingFFmpegDecoder::Seek(double seconds) {
    if (_format == nullptr || _videoStream < 0) {
        return false;
    }
    const double clamped = std::max(0.0, seconds);
    const int64_t timestamp = static_cast<int64_t>(
        clamped / av_q2d(_videoTimeBase));
    const int result =
        av_seek_frame(_format, _videoStream, timestamp, AVSEEK_FLAG_BACKWARD);
    if (result < 0) {
        return false;
    }
    if (_videoCodec != nullptr) {
        avcodec_flush_buffers(_videoCodec);
    }
    if (_audioCodec != nullptr) {
        avcodec_flush_buffers(_audioCodec);
    }
    _pendingVideo.clear();
    _pendingAudio.clear();
    return true;
}

// sws_scale 的输出行宽必须配 BGRA（width * 4），和纹理上传的 pitch 是同一对
InkingDecodeStepResult InkingFFmpegDecoder::DecodePacket(AVPacket* packet, std::string& err) {
    if (packet->stream_index == _videoStream) {
        if (avcodec_send_packet(_videoCodec, packet) < 0) {
            return InkingDecodeStepResult::Idle;
        }
        AVFrame* frame = av_frame_alloc();
        if (frame == nullptr) {
            err = "帧对象分配失败";
            return InkingDecodeStepResult::Error;
        }
        while (avcodec_receive_frame(_videoCodec, frame) >= 0) {
            const int width = frame->width > 0 ? frame->width : _videoWidth;
            const int height = frame->height > 0 ? frame->height : _videoHeight;
            if (width > 0 && height > 0) {
                if (_scaler == nullptr || _scalerWidth != width
                    || _scalerHeight != height) {
                    if (_scaler != nullptr) {
                        sws_freeContext(_scaler);
                    }
                    _scaler = sws_getContext(width, height,
                                             static_cast<AVPixelFormat>(frame->format),
                                             width, height, AV_PIX_FMT_BGRA,
                                             SWS_BILINEAR, nullptr, nullptr, nullptr);
                    _scalerWidth = width;
                    _scalerHeight = height;
                }
                if (_scaler != nullptr) {
                    InkingDecodedVideoFrame out;
                    out.width = width;
                    out.height = height;
                    out.bgra.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
                    std::uint8_t* dst[4] = {out.bgra.data(), nullptr, nullptr, nullptr};
                    int dstLinesize[4] = {width * 4, 0, 0, 0};
                    sws_scale(_scaler, frame->data, frame->linesize, 0, height, dst,
                              dstLinesize);
                    out.ptsSeconds = frame->pts == AV_NOPTS_VALUE
                                         ? 0.0
                                         : static_cast<double>(frame->pts)
                                               * av_q2d(_videoTimeBase);
                    _pendingVideo.push_back(std::move(out));
                }
            }
            av_frame_unref(frame);
        }
        av_frame_free(&frame);
    } else if (_audioCodec != nullptr && _audioStream >= 0
               && packet->stream_index == _audioStream) {
        if (avcodec_send_packet(_audioCodec, packet) < 0) {
            return InkingDecodeStepResult::Idle;
        }
        AVFrame* frame = av_frame_alloc();
        if (frame == nullptr) {
            err = "帧对象分配失败";
            return InkingDecodeStepResult::Error;
        }
        while (avcodec_receive_frame(_audioCodec, frame) >= 0) {
            if (_resampler == nullptr) {
                AVChannelLayout outLayout;
                av_channel_layout_default(&outLayout, kAudioOutputChannels);
                if (swr_alloc_set_opts2(&_resampler, &outLayout, AV_SAMPLE_FMT_S16,
                                        kAudioOutputRate, &_audioCodec->ch_layout,
                                        _audioCodec->sample_fmt,
                                        _audioCodec->sample_rate, 0, nullptr)
                    < 0) {
                    av_channel_layout_uninit(&outLayout);
                    av_frame_free(&frame);
                    err = "重采样器创建失败";
                    return InkingDecodeStepResult::Error;
                }
                av_channel_layout_uninit(&outLayout);
                if (swr_init(_resampler) < 0) {
                    swr_free(&_resampler);
                    av_frame_free(&frame);
                    err = "重采样器初始化失败";
                    return InkingDecodeStepResult::Error;
                }
            }
            const int capacity = swr_get_out_samples(_resampler, frame->nb_samples);
            if (capacity > 0) {
                InkingDecodedAudioChunk out;
                out.s16Bytes.resize(static_cast<std::size_t>(capacity) * kAudioOutputChannels
                                    * sizeof(std::int16_t));
                std::uint8_t* dst[1] = {out.s16Bytes.data()};
                const int got = swr_convert(
                    _resampler, dst, capacity,
                    const_cast<const std::uint8_t**>(frame->extended_data),
                    frame->nb_samples);
                if (got > 0) {
                    out.s16Bytes.resize(static_cast<std::size_t>(got) * kAudioOutputChannels
                                        * sizeof(std::int16_t));
                    out.ptsSeconds = frame->pts == AV_NOPTS_VALUE
                                         ? 0.0
                                         : static_cast<double>(frame->pts)
                                               * av_q2d(_format->streams[_audioStream]->time_base);
                    _pendingAudio.push_back(std::move(out));
                }
            }
            av_frame_unref(frame);
        }
        av_frame_free(&frame);
    }
    return InkingDecodeStepResult::Idle;
}

InkingDecodeStepResult InkingFFmpegDecoder::Step(InkingDecodedVideoFrame& outFrame,
                                                 InkingDecodedAudioChunk& outAudio,
                                                 std::string& err) {
    if (_format == nullptr) {
        return InkingDecodeStepResult::EndOfStream;
    }
    if (!_pendingVideo.empty()) {
        outFrame = std::move(_pendingVideo.front());
        _pendingVideo.pop_front();
        return InkingDecodeStepResult::Video;
    }
    if (!_pendingAudio.empty()) {
        outAudio = std::move(_pendingAudio.front());
        _pendingAudio.pop_front();
        return InkingDecodeStepResult::Audio;
    }

    AVPacket* packet = av_packet_alloc();
    if (packet == nullptr) {
        err = "包对象分配失败";
        return InkingDecodeStepResult::Error;
    }
    for (int guard = 0; guard < 64; ++guard) {
        const int read = av_read_frame(_format, packet);
        if (read < 0) {
            av_packet_free(&packet);
            return InkingDecodeStepResult::EndOfStream;
        }
        const InkingDecodeStepResult produced = DecodePacket(packet, err);
        av_packet_unref(packet);
        if (produced == InkingDecodeStepResult::Error) {
            av_packet_free(&packet);
            return InkingDecodeStepResult::Error;
        }
        if (!_pendingVideo.empty()) {
            outFrame = std::move(_pendingVideo.front());
            _pendingVideo.pop_front();
            av_packet_free(&packet);
            return InkingDecodeStepResult::Video;
        }
        if (!_pendingAudio.empty()) {
            outAudio = std::move(_pendingAudio.front());
            _pendingAudio.pop_front();
            av_packet_free(&packet);
            return InkingDecodeStepResult::Audio;
        }
    }
    av_packet_free(&packet);
    return InkingDecodeStepResult::EndOfStream;
}

#else

// 没接 FFmpeg 的空档实现：Open 必失败并写明原因，绝不假装能播
class InkingUnavailableDecoder final : public InkingVideoDecoder {
public:
    bool Open(const std::uint8_t*, std::size_t, std::string& err) override {
        err = "本构建未启用 FFmpeg（CMake 未探测到 libavcodec/libavformat）";
        return false;
    }
    void Close() override {}
    bool Seek(double) override { return false; }
    InkingDecodeStepResult Step(InkingDecodedVideoFrame&, InkingDecodedAudioChunk&,
                                std::string&) override {
        return InkingDecodeStepResult::EndOfStream;
    }
    double DurationSeconds() const override { return 0.0; }
    int VideoWidth() const override { return 0; }
    int VideoHeight() const override { return 0; }
    bool HasAudioTrack() const override { return false; }
};

#endif

}  // namespace

std::unique_ptr<InkingVideoDecoder> InkingCreateVideoDecoder() {
#if defined(INK_HAS_FFMPEG)
    return std::make_unique<InkingFFmpegDecoder>();
#else
    return std::make_unique<InkingUnavailableDecoder>();
#endif
}
