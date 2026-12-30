#include <GalaxyEggbert/Audio/Audio.hpp>

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace GalaxyEggbert::Audio
{
    namespace
    {
        void PlayTrack(MIX_Track* track, bool loop)
        {
            constexpr int kForever = -1;
            const SDL_PropertiesID options = SDL_CreateProperties();
            SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, loop ? kForever : 0);
            if (!MIX_PlayTrack(track, options))
            {
                std::cerr << "GalaxyEggbert: a sound does not play: " << SDL_GetError() << std::endl;
            }
            SDL_DestroyProperties(options);
        }
    }

    Mixer::Mixer()
    {
        // SDL itself follows the player's choice of loudspeakers, also when they are changed or pulled out.
        ready_ = MIX_Init();
        if (ready_)
        {
            mixer_ = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
        }
        if (mixer_ == nullptr)
        {
            std::cerr << "GalaxyEggbert: no sound: " << SDL_GetError() << std::endl;
        }
    }

    Mixer::~Mixer()
    {
        MIX_DestroyMixer(mixer_);
        if (ready_)
        {
            MIX_Quit();
        }
    }

    Clip::Clip(const Mixer& mixer, const std::string& path) : mixer_(mixer.mixer_)
    {
        if (!mixer.ready_)
        {
            return;
        }
        constexpr bool kDecodeNow = true;
        audio_ = MIX_LoadAudio(mixer_, path.c_str(), kDecodeNow);
        if (audio_ == nullptr)
        {
            throw std::runtime_error(path + ": " + SDL_GetError());
        }
        const Sint64 frames = MIX_GetAudioDuration(audio_);
        SDL_AudioSpec spec{};
        if (frames > 0 && MIX_GetAudioFormat(audio_, &spec) && spec.freq > 0)
        {
            seconds_ = static_cast<double>(frames) / spec.freq;
        }
    }

    Clip::~Clip()
    {
        MIX_DestroyAudio(audio_);
    }

    Voice::Voice(const Clip& clip, bool loop) : loop_(loop)
    {
        if (clip.mixer_ != nullptr && clip.audio_ != nullptr)
        {
            track_ = MIX_CreateTrack(clip.mixer_);
            MIX_SetTrackAudio(track_, clip.audio_);
        }
    }

    Voice::~Voice()
    {
        MIX_DestroyTrack(track_);
    }

    void Voice::Play(float volume, float octavesUp)
    {
        if (track_ == nullptr)
        {
            return;
        }
        MIX_SetTrackGain(track_, std::clamp(volume, 0.0f, 1.0f));
        MIX_SetTrackFrequencyRatio(track_, std::exp2(std::clamp(octavesUp, -1.0f, 1.0f)));
        PlayTrack(track_, loop_);
    }

    void Voice::Stop()
    {
        if (track_ != nullptr)
        {
            MIX_StopTrack(track_, 0);
        }
    }

    bool Voice::IsPlaying() const
    {
        return track_ != nullptr && MIX_TrackPlaying(track_);
    }

    Music::Music(const Mixer& mixer, const std::string& path, float volume)
    {
        if (mixer.mixer_ == nullptr)
        {
            return;
        }
        constexpr bool kDecodeNow = false;
        audio_ = MIX_LoadAudio(mixer.mixer_, path.c_str(), kDecodeNow);
        if (audio_ == nullptr)
        {
            throw std::runtime_error(path + ": " + SDL_GetError());
        }
        track_ = MIX_CreateTrack(mixer.mixer_);
        MIX_SetTrackAudio(track_, audio_);
        SetVolume(volume);
        PlayTrack(track_, true);
    }

    Music::~Music()
    {
        MIX_DestroyTrack(track_);
        MIX_DestroyAudio(audio_);
    }

    void Music::SetVolume(float volume)
    {
        if (track_ != nullptr)
        {
            MIX_SetTrackGain(track_, std::clamp(volume, 0.0f, 1.0f));
        }
    }
}
