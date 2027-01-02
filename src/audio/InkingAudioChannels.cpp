#include "InkingAudioState.h"

#include <string>
#include <vector>

namespace {

void StartBgm(InkingSoundId sound, float fadeInSeconds, float volume) {
    AudioState& audio = AudioStateInstance();
    const Sound* loaded = AudioFindSound(sound);
    if (loaded == nullptr || loaded->payload.audio == nullptr || audio.bgmTrack == nullptr) {
        return;
    }
    MIX_SetTrackAudio(audio.bgmTrack, loaded->payload.audio);
    MIX_SetTrackPlaybackPosition(audio.bgmTrack, 0);

    SDL_PropertiesID props = SDL_CreateProperties();
    if (props != 0) {
        SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, -1);
        if (!MIX_PlayTrack(audio.bgmTrack, props)) {
            AudioLogWarn(std::string("BGM 起播失败：") + SDL_GetError());
        }
        SDL_DestroyProperties(props);
    } else {
        MIX_SetTrackLoops(audio.bgmTrack, -1);
        if (!MIX_PlayTrack(audio.bgmTrack, 0)) {
            AudioLogWarn(std::string("BGM 起播失败：") + SDL_GetError());
        }
    }

    audio.bgmSound = sound;
    audio.bgmVolume = AudioClamp01(volume);
    audio.bgmRequested = true;
    if (fadeInSeconds > 0.0f) {
        audio.bgmGain = 0.0f;
        audio.bgmFadeTarget = 1.0f;
        audio.bgmFadePerSecond = 1.0f / fadeInSeconds;
    } else {
        audio.bgmGain = 1.0f;
        audio.bgmFadeTarget = 1.0f;
        audio.bgmFadePerSecond = 0.0f;
    }
    ++audio.stats.voicesStarted;
    AudioApplyVolumes();
}

void RetireBgm(float fadeOutSeconds) {
    AudioState& audio = AudioStateInstance();
    if (!audio.bgmRequested) {
        return;
    }
    audio.bgmRequested = false;
    if (audio.bgmTrack == nullptr) {
        return;
    }
    if (fadeOutSeconds > 0.0f) {
        if (audio.fading.active && audio.fading.track != nullptr) {
            MIX_StopTrack(audio.fading.track, 0);
        }
        MIX_Track* spare = audio.fading.track;
        if (spare != nullptr) {
            const Sint64 position = MIX_GetTrackPlaybackPosition(audio.bgmTrack);
            const Sound* loaded = AudioFindSound(audio.bgmSound);
            if (loaded != nullptr && loaded->payload.audio != nullptr) {
                MIX_SetTrackAudio(spare, loaded->payload.audio);
                MIX_SetTrackLoops(spare, -1);
                MIX_SetTrackPlaybackPosition(spare, position > 0 ? position : 0);
                MIX_PlayTrack(spare, 0);
            }
            audio.fading.active = true;
            audio.fading.gain = audio.bgmGain;
            audio.fading.fadePerSecond = audio.bgmGain / fadeOutSeconds;
        }
        MIX_StopTrack(audio.bgmTrack, 0);
    } else {
        MIX_StopTrack(audio.bgmTrack, 0);
    }
    audio.bgmGain = 0.0f;
    audio.bgmVolume = 0.0f;
    audio.bgmSound = InkingInvalidSound;
    AudioApplyVolumes();
}

MIX_Track* AcquireSeTrack(SeVoice** outVoice) {
    AudioState& audio = AudioStateInstance();
    for (SeVoice& voice : audio.seVoices) {
        if (!voice.active) {
            *outVoice = &voice;
            return voice.track;
        }
    }
    SeVoice* oldest = &audio.seVoices.front();
    for (SeVoice& voice : audio.seVoices) {
        if (voice.serial < oldest->serial) {
            oldest = &voice;
        }
    }
    if (oldest->track != nullptr) {
        MIX_StopTrack(oldest->track, 0);
    }
    *outVoice = oldest;
    return oldest->track;
}

}  // namespace

void InkingAudioPlayBgm(InkingSoundId sound, float fadeInSeconds, float volume) {
    AudioState& audio = AudioStateInstance();
    if (!InkingAudioIsReady(sound) || audio.bgmTrack == nullptr) {
        return;
    }
    if (audio.bgmRequested) {
        RetireBgm(fadeInSeconds > 0.0f ? fadeInSeconds : 0.0f);
    }
    StartBgm(sound, fadeInSeconds, volume);
}

void InkingAudioPlayBgmAsync(InkingSoundId sound, float fadeInSeconds, float volume) {
    AudioState& audio = AudioStateInstance();
    if (sound == InkingInvalidSound) {
        return;
    }
    if (InkingAudioIsReady(sound)) {
        InkingAudioPlayBgm(sound, fadeInSeconds, volume);
        return;
    }
    if (InkingAudioLoadStateOf(sound) != InkingAudioLoadState::Loading) {
        return;
    }
    audio.hasPendingBgm = true;
    audio.pendingBgm = sound;
    audio.pendingBgmFade = fadeInSeconds;
    audio.pendingBgmVolume = volume;
}

void InkingAudioStopBgm(float fadeOutSeconds) {
    AudioState& audio = AudioStateInstance();
    audio.hasPendingBgm = false;
    RetireBgm(fadeOutSeconds);
}

void InkingAudioPauseBgm() {
    AudioState& audio = AudioStateInstance();
    if (audio.bgmTrack != nullptr && audio.bgmRequested) {
        MIX_PauseTrack(audio.bgmTrack);
    }
    if (audio.fading.active && audio.fading.track != nullptr) {
        MIX_PauseTrack(audio.fading.track);
    }
}

void InkingAudioResumeBgm() {
    AudioState& audio = AudioStateInstance();
    if (audio.bgmTrack != nullptr && audio.bgmRequested) {
        MIX_ResumeTrack(audio.bgmTrack);
    }
    if (audio.fading.active && audio.fading.track != nullptr) {
        MIX_ResumeTrack(audio.fading.track);
    }
}

bool InkingAudioIsBgmPlaying() {
    AudioState& audio = AudioStateInstance();
    return audio.bgmRequested && audio.bgmTrack != nullptr
        && MIX_TrackPlaying(audio.bgmTrack);
}

bool InkingAudioIsBgmPaused() {
    AudioState& audio = AudioStateInstance();
    return audio.bgmTrack != nullptr && MIX_TrackPaused(audio.bgmTrack);
}

float InkingAudioBgmVolume() {
    const AudioState& audio = AudioStateInstance();
    if (!audio.bgmRequested) {
        return 0.0f;
    }
    return audio.channelVolume[static_cast<int>(InkingAudioChannel::Bgm)] * audio.bgmVolume
         * audio.bgmGain;
}

float InkingAudioBgmPositionSeconds() {
    AudioState& audio = AudioStateInstance();
    if (audio.bgmTrack == nullptr) {
        return 0.0f;
    }
    const Sint64 frames = MIX_GetTrackPlaybackPosition(audio.bgmTrack);
    if (frames < 0) {
        return 0.0f;
    }
    return static_cast<float>(MIX_TrackFramesToMS(audio.bgmTrack, frames)) / 1000.0f;
}

void InkingAudioPlaySe(InkingSoundId sound, float volume) {
    AudioState& audio = AudioStateInstance();
    if (!InkingAudioIsReady(sound)) {
        return;
    }
    const Sound* loaded = AudioFindSound(sound);
    if (loaded == nullptr || audio.seVoices.empty()) {
        return;
    }

    SeVoice* voice = nullptr;
    MIX_Track* track = AcquireSeTrack(&voice);
    if (track == nullptr || voice == nullptr) {
        return;
    }
    MIX_SetTrackAudio(track, loaded->payload.audio);
    MIX_SetTrackLoops(track, 0);
    MIX_SetTrackPlaybackPosition(track, 0);
    MIX_PlayTrack(track, 0);

    voice->sound = sound;
    voice->volume = AudioClamp01(volume);
    voice->active = true;
    voice->serial = ++audio.seSerial;
    ++audio.stats.voicesStarted;
    AudioApplyVolumes();
}

void InkingAudioPlaySeAsync(InkingSoundId sound, float volume) { InkingAudioPlaySe(sound, volume); }

std::uint32_t InkingAudioActiveSeCount() {
    std::uint32_t count = 0;
    for (const SeVoice& voice : AudioStateInstance().seVoices) {
        if (voice.active) {
            ++count;
        }
    }
    return count;
}

void InkingAudioPlayVoice(InkingSoundId sound, float volume) {
    AudioState& audio = AudioStateInstance();
    if (!InkingAudioIsReady(sound) || audio.voiceTrack == nullptr) {
        return;
    }
    const Sound* loaded = AudioFindSound(sound);
    if (loaded == nullptr) {
        return;
    }
    MIX_SetTrackAudio(audio.voiceTrack, loaded->payload.audio);
    MIX_SetTrackLoops(audio.voiceTrack, 0);
    MIX_SetTrackPlaybackPosition(audio.voiceTrack, 0);
    MIX_PlayTrack(audio.voiceTrack, 0);

    audio.voiceSound = sound;
    audio.voiceVolume = AudioClamp01(volume);
    audio.voiceRequested = true;
    ++audio.stats.voicesStarted;
    AudioApplyVolumes();
}

void InkingAudioPlayVoiceAsync(InkingSoundId sound, float volume) {
    AudioState& audio = AudioStateInstance();
    InkingAudioStopVoice();
    if (sound == InkingInvalidSound) {
        return;
    }
    if (InkingAudioIsReady(sound)) {
        InkingAudioPlayVoice(sound, volume);
        return;
    }
    if (InkingAudioLoadStateOf(sound) != InkingAudioLoadState::Loading) {
        return;
    }
    audio.hasPendingVoice = true;
    audio.pendingVoice = sound;
    audio.pendingVoiceVolume = volume;
}

void InkingAudioStopVoice() {
    AudioState& audio = AudioStateInstance();
    audio.hasPendingVoice = false;
    audio.pendingVoice = InkingInvalidSound;
    if (audio.voiceTrack != nullptr) {
        MIX_StopTrack(audio.voiceTrack, 0);
    }
    audio.voiceSound = InkingInvalidSound;
    audio.voiceRequested = false;
}

bool InkingAudioIsVoicePlaying() {
    AudioState& audio = AudioStateInstance();
    return audio.voiceRequested && audio.voiceTrack != nullptr
        && MIX_TrackPlaying(audio.voiceTrack);
}

float InkingAudioVoicePositionSeconds() {
    AudioState& audio = AudioStateInstance();
    if (audio.voiceTrack == nullptr) {
        return 0.0f;
    }
    const Sint64 frames = MIX_GetTrackPlaybackPosition(audio.voiceTrack);
    if (frames < 0) {
        return 0.0f;
    }
    return static_cast<float>(MIX_TrackFramesToMS(audio.voiceTrack, frames)) / 1000.0f;
}

float InkingAudioVoiceVolume() {
    const AudioState& audio = AudioStateInstance();
    if (!audio.voiceRequested) {
        return 0.0f;
    }
    return audio.channelVolume[static_cast<int>(InkingAudioChannel::Voice)]
         * audio.voiceVolume;
}
