#include "InkingVideoPlayer.h"

#include <algorithm>
#include <chrono>
#include <utility>

InkingVideoDecoder::~InkingVideoDecoder() = default;

InkingPcmSink::~InkingPcmSink() = default;

namespace {

constexpr std::size_t kMaxQueuedFrames = 3;
constexpr std::size_t kMaxQueuedAudioBytes = 192000;
constexpr double kDropThresholdSeconds = 0.06;
constexpr double kPresentAheadSeconds = 0.005;
constexpr int kAudioOutputRate = 48000;
constexpr int kAudioOutputChannels = 2;

}  // namespace

InkingVideoPlayer::InkingVideoPlayer()
    : _decoder(InkingCreateVideoDecoder()), _sink(InkingCreateDefaultPcmSink()) {
    _worker = std::thread(&InkingVideoPlayer::WorkerLoop, this);
}

InkingVideoPlayer::InkingVideoPlayer(std::unique_ptr<InkingVideoDecoder> decoder,
                                     std::unique_ptr<InkingPcmSink> sink)
    : _decoder(std::move(decoder)), _sink(std::move(sink)) {
    if (_decoder == nullptr) {
        _decoder = InkingCreateVideoDecoder();
    }
    if (_sink == nullptr) {
        _sink = InkingCreateDefaultPcmSink();
    }
    _worker = std::thread(&InkingVideoPlayer::WorkerLoop, this);
}

InkingVideoPlayer::~InkingVideoPlayer() {
    _quit.store(true);
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _hasPendingOpen = false;
        _closeRequested = false;
    }
    _room.notify_all();
    if (_worker.joinable()) {
        _worker.join();
    }
    if (_sink != nullptr) {
        _sink->Close();
        _sink.reset();
    }
    _decoder.reset();
    _sourceBytes.clear();
    _sourceBytes.shrink_to_fit();
}

bool InkingVideoPlayer::OpenBytes(std::vector<std::uint8_t> bytes, bool autoplay) {
    if (bytes.empty()) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _pendingBytes = std::move(bytes);
        _pendingAutoplay = autoplay;
        _hasPendingOpen = true;
    }
    _room.notify_all();
    return true;
}

void InkingVideoPlayer::CloseSource() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _closeRequested = true;
        _hasPendingOpen = false;
        _hasPendingSeek = false;
        _playing = false;
        _finished = false;
        _openedFlag = false;
        _finishedFlag = false;
        _hasPresent = false;
        _present = InkingVideoPresentFrame{};
    }
    if (_sink != nullptr) {
        _sink->Close();
    }
    _room.notify_all();
}

void InkingVideoPlayer::Play() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (!_opened) {
            return;
        }
        if (_finished && !_loop) {
            PostSeekLocked(0.0);
        }
        _finished = false;
        _playing = true;
    }
    if (_sink != nullptr && _sink->IsValid()) {
        _sink->SetPlaying(true);
    }
    _room.notify_all();
}

void InkingVideoPlayer::Pause() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (!_opened) {
            return;
        }
        _playing = false;
    }
    if (_sink != nullptr && _sink->IsValid()) {
        _sink->SetPlaying(false);
    }
}

void InkingVideoPlayer::Stop() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (!_opened) {
            return;
        }
        _playing = false;
        _finished = false;
        _finishedFlag = false;
        PostSeekLocked(0.0);
        _position = 0.0;
        _clockBase = 0.0;
    }
    if (_sink != nullptr && _sink->IsValid()) {
        _sink->SetPlaying(false);
    }
    _room.notify_all();
}

void InkingVideoPlayer::Seek(double seconds) {
    double clamped = 0.0;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (!_opened) {
            return;
        }
        clamped = std::max(0.0, seconds);
        if (_duration > 0.0) {
            clamped = std::min(clamped, _duration);
        }
        PostSeekLocked(clamped);
    }
    if (_sink != nullptr) {
        _sink->Close();
    }
    _room.notify_all();
}

void InkingVideoPlayer::SetLoop(bool loop) {
    std::lock_guard<std::mutex> lock(_mutex);
    _loop = loop;
    _room.notify_all();
}

void InkingVideoPlayer::SetVolume(float volume) {
    float clamped = 0.0f;
    bool muted = false;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _volume = std::clamp(volume, 0.0f, 1.0f);
        clamped = _volume;
        muted = _muted;
    }
    if (_sink != nullptr && _sink->IsValid()) {
        _sink->SetVolume(muted ? 0.0f : clamped);
    }
}

void InkingVideoPlayer::SetMuted(bool muted) {
    float volume = 1.0f;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _muted = muted;
        volume = _volume;
    }
    if (_sink != nullptr && _sink->IsValid()) {
        _sink->SetVolume(muted ? 0.0f : volume);
    }
}

void InkingVideoPlayer::Tick(double deltaSeconds) {
    std::unique_lock<std::mutex> lock(_mutex);
    if (!_opened) {
        return;
    }

    if (_loopReset.exchange(false)) {
        _clockBase = 0.0;
        _position = 0.0;
        _finished = false;
        _sinkNeedsRebuild = true;
    }
    if (_sinkNeedsRebuild) {
        _sinkNeedsRebuild = false;
        if (_sink != nullptr) {
            _sink->Close();
        }
        if (_hasAudio && _sink != nullptr) {
            if (_sink->Open(kAudioOutputRate, kAudioOutputChannels)) {
                _sink->SetVolume(_muted ? 0.0f : _volume);
                _sink->SetPlaying(_playing);
            }
        }
    }
    if (!_playing) {
        return;
    }

    if (_hasAudio && _sink != nullptr && _sink->IsValid()) {
        while (_sink->WantsData()) {
            if (_audio.empty()) {
                break;
            }
            InkingDecodedAudioChunk chunk = std::move(_audio.front().chunk);
            _audio.pop_front();
            _audioBytes -= chunk.s16Bytes.size();
            const std::size_t left =
                _sink->Push(chunk.s16Bytes.data(), chunk.s16Bytes.size());
            if (left > 0) {
                chunk.s16Bytes.erase(
                    chunk.s16Bytes.begin(),
                    chunk.s16Bytes.end() - static_cast<std::ptrdiff_t>(left));
                _audioBytes += chunk.s16Bytes.size();
                _audio.push_front(QueuedAudio{std::move(chunk)});
                break;
            }
            _room.notify_all();
        }
        const float sinkPosition = _sink->PositionSeconds();
        if (sinkPosition > 0.0f) {
            _position = _clockBase + static_cast<double>(sinkPosition);
        } else if (_clockStarted) {
            _position += deltaSeconds;
        }
    } else if (_clockStarted) {
        _position += deltaSeconds;
    }
    if (_duration > 0.0 && _position > _duration) {
        _position = _duration;
    }

    const std::uint64_t generation = _seekGeneration.load();
    while (!_frames.empty() && _frames.front().generation < generation) {
        _frames.pop_front();
        ++_dropped;
    }
    while (_frames.size() > 1
           && _frames.front().frame.ptsSeconds < _position - kDropThresholdSeconds) {
        _frames.pop_front();
        ++_dropped;
    }
    if (!_frames.empty()
        && _frames.front().frame.ptsSeconds <= _position + kPresentAheadSeconds) {
        InkingDecodedVideoFrame& front = _frames.front().frame;
        _present.bgra = std::move(front.bgra);
        _present.ptsSeconds = front.ptsSeconds;
        _present.width = front.width;
        _present.height = front.height;
        _hasPresent = true;
        _frames.pop_front();
        ++_presented;
        _clockStarted = true;
        _room.notify_all();
    }

    if (_atEnd.load() && _frames.empty() && !_finished) {
        _finished = true;
        _playing = false;
        _finishedFlag = true;
        if (_sink != nullptr && _sink->IsValid()) {
            _sink->SetPlaying(false);
        }
    }
}

bool InkingVideoPlayer::TakePresentFrame(InkingVideoPresentFrame& out) {
    std::lock_guard<std::mutex> lock(_mutex);
    if (!_hasPresent) {
        return false;
    }
    out = std::move(_present);
    _hasPresent = false;
    _present = InkingVideoPresentFrame{};
    return true;
}

bool InkingVideoPlayer::IsOpened() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _opened;
}

bool InkingVideoPlayer::IsPlaying() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _playing;
}

bool InkingVideoPlayer::IsFinished() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _finished;
}

bool InkingVideoPlayer::IsAtEnd() const {
    return _atEnd.load();
}

bool InkingVideoPlayer::HasAudioTrack() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _hasAudio;
}

bool InkingVideoPlayer::ConsumeOpenedFlag() {
    std::lock_guard<std::mutex> lock(_mutex);
    const bool flag = _openedFlag;
    _openedFlag = false;
    return flag;
}

bool InkingVideoPlayer::ConsumeFinishedFlag() {
    std::lock_guard<std::mutex> lock(_mutex);
    const bool flag = _finishedFlag;
    _finishedFlag = false;
    return flag;
}

double InkingVideoPlayer::GetPositionSeconds() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _position;
}

double InkingVideoPlayer::GetDurationSeconds() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _duration;
}

int InkingVideoPlayer::GetVideoWidth() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _videoWidth;
}

int InkingVideoPlayer::GetVideoHeight() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _videoHeight;
}

std::string InkingVideoPlayer::GetLastError() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _lastError;
}

std::uint32_t InkingVideoPlayer::GetDecodedFrameCount() const {
    return _decoded.load();
}

std::uint32_t InkingVideoPlayer::GetPresentedFrameCount() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _presented;
}

std::uint32_t InkingVideoPlayer::GetDroppedFrameCount() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _dropped;
}

void InkingVideoPlayer::PostSeekLocked(double seconds) {
    _hasPendingSeek = true;
    _pendingSeekSeconds = seconds;
    _finished = false;
    _finishedFlag = false;
    _clockBase = seconds;
    _position = seconds;
    _hasPresent = false;
    _present = InkingVideoPresentFrame{};
    _sinkNeedsRebuild = true;
    _frames.clear();
    _audio.clear();
    _audioBytes = 0;
    _seekGeneration.fetch_add(1);
}

void InkingVideoPlayer::ApplyPendingOpen(std::unique_lock<std::mutex>& lock) {    std::vector<std::uint8_t> bytes = std::move(_pendingBytes);
    _pendingBytes.clear();
    const bool autoplay = _pendingAutoplay;
    _hasPendingOpen = false;
    lock.unlock();

    _decoder->Close();
    _sourceBytes = std::move(bytes);
    std::string err;
    const bool ok = _decoder->Open(_sourceBytes.data(), _sourceBytes.size(), err);
    const double duration = ok ? _decoder->DurationSeconds() : 0.0;
    const int width = ok ? _decoder->VideoWidth() : 0;
    const int height = ok ? _decoder->VideoHeight() : 0;
    const bool hasAudio = ok && _decoder->HasAudioTrack();

    lock.lock();
    _opened = ok;
    _lastError = ok ? std::string{} : err;
    _duration = duration;
    _videoWidth = width;
    _videoHeight = height;
    _hasAudio = hasAudio;
    _finished = false;
    _finishedFlag = false;
    _playing = false;
    _position = 0.0;
    _clockBase = 0.0;
    _clockStarted = false;
    _frames.clear();
    _audio.clear();
    _audioBytes = 0;
    _hasPresent = false;
    _present = InkingVideoPresentFrame{};
    _sinkNeedsRebuild = true;
    if (ok) {
        _openedFlag = true;
        _playing = autoplay;
    }
    _atEnd.store(false);
    lock.unlock();
    _room.notify_all();
}

void InkingVideoPlayer::WorkerLoop() {
    while (!_quit.load()) {
        bool doOpen = false;
        bool doSeek = false;
        double seekTarget = 0.0;
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _room.wait_for(lock, std::chrono::milliseconds(50), [this] {
                return _quit.load() || _hasPendingOpen || _closeRequested
                    || _hasPendingSeek || _opened;
            });
            doOpen = _hasPendingOpen;
            doSeek = _hasPendingSeek;
            seekTarget = _pendingSeekSeconds;
        }
        if (_quit.load()) {
            break;
        }
        if (_closeRequested) {
            _decoder->Close();
            _sourceBytes.clear();
            _sourceBytes.shrink_to_fit();
            std::unique_lock<std::mutex> lock(_mutex);
            _closeRequested = false;
            _opened = false;
            _playing = false;
            _finished = false;
            _hasAudio = false;
            _duration = 0.0;
            _videoWidth = 0;
            _videoHeight = 0;
            _lastError.clear();
            _position = 0.0;
            _clockBase = 0.0;
            _clockStarted = false;
            _frames.clear();
            _audio.clear();
            _audioBytes = 0;
            _atEnd.store(false);
            lock.unlock();
            _room.notify_all();
            continue;
        }
        if (doOpen) {
            std::unique_lock<std::mutex> lock(_mutex);
            ApplyPendingOpen(lock);
            continue;
        }
        if (doSeek) {
            _decoder->Seek(seekTarget);
            {
                std::unique_lock<std::mutex> lock(_mutex);
                _hasPendingSeek = false;
                _frames.clear();
                _audio.clear();
                _audioBytes = 0;
            }
            _seekGeneration.fetch_add(1);
            _atEnd.store(false);
            _room.notify_all();
            continue;
        }

        bool opened = false;
        bool loop = false;
        {
            std::lock_guard<std::mutex> lock(_mutex);
            opened = _opened;
            loop = _loop;
        }
        if (!opened) {
            continue;
        }

        InkingDecodedVideoFrame frame;
        InkingDecodedAudioChunk chunk;
        std::string err;
        const InkingDecodeStepResult result = _decoder->Step(frame, chunk, err);
        if (result == InkingDecodeStepResult::Video) {
            bool queued = false;
            {
                std::unique_lock<std::mutex> lock(_mutex);
                // 真等待到队列有空位（或收到换片/退出等命令）再入队：
                // 不能用 wait_for 超时后仍无条件 push，否则队列满时背压失效、帧会无限堆积
                _room.wait(lock, [this] {
                    return _quit.load() || _hasPendingOpen || _closeRequested
                        || _hasPendingSeek || _frames.size() < kMaxQueuedFrames;
                });
                if (!_quit.load() && !_hasPendingOpen && !_closeRequested
                    && !_hasPendingSeek) {
                    _frames.push_back(
                        QueuedFrame{std::move(frame), _seekGeneration.load()});
                    queued = true;
                }
            }
            if (queued) {
                _decoded.fetch_add(1);
                _room.notify_all();
            }
        } else if (result == InkingDecodeStepResult::Audio) {
            bool queued = false;
            {
                std::unique_lock<std::mutex> lock(_mutex);
                // 同上：音频队列满了就真等，别超时后继续塞
                _room.wait(lock, [this] {
                    return _quit.load() || _hasPendingOpen || _closeRequested
                        || _hasPendingSeek
                        || _audioBytes < kMaxQueuedAudioBytes;
                });
                if (!_quit.load() && !_hasPendingOpen && !_closeRequested
                    && !_hasPendingSeek) {
                    _audioBytes += chunk.s16Bytes.size();
                    _audio.push_back(QueuedAudio{std::move(chunk)});
                    queued = true;
                }
            }
            if (queued) {
                _room.notify_all();
            }
        } else if (result == InkingDecodeStepResult::EndOfStream) {
            if (loop) {
                _decoder->Seek(0.0);
                {
                    std::unique_lock<std::mutex> lock(_mutex);
                    _frames.clear();
                    _audio.clear();
                    _audioBytes = 0;
                }
                _seekGeneration.fetch_add(1);
                _atEnd.store(false);
                _loopReset.store(true);
                _room.notify_all();
            } else {
                _atEnd.store(true);
                std::unique_lock<std::mutex> lock(_mutex);
                _room.wait_for(lock, std::chrono::milliseconds(50), [this] {
                    return _quit.load() || _hasPendingOpen || _closeRequested
                        || _hasPendingSeek;
                });
            }
        } else if (result == InkingDecodeStepResult::Error) {
            {
                std::lock_guard<std::mutex> lock(_mutex);
                _lastError = err;
            }
            _atEnd.store(true);
        }
    }
    _decoder->Close();
}
