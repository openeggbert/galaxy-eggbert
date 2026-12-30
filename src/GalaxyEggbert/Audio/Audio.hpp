#pragma once

#include <string>

struct MIX_Mixer;
struct MIX_Audio;
struct MIX_Track;

namespace GalaxyEggbert::Audio
{
    // The loudspeakers. A computer without any still plays the game: everything below then does nothing.
    // It must outlive the clips, voices and music made with it.
    class Mixer
    {
    public:
        Mixer();
        ~Mixer();
        Mixer(const Mixer&) = delete;
        Mixer& operator=(const Mixer&) = delete;

        [[nodiscard]] bool HasOutput() const noexcept { return mixer_ != nullptr; }

    private:
        friend class Clip;
        friend class Voice;
        friend class Music;
        MIX_Mixer* mixer_ = nullptr; // nullptr without loudspeakers
        bool ready_ = false;         // SDL_mixer can read sound files
    };

    // One recorded sound, in memory as it will be played. Its length is known also without loudspeakers.
    class Clip
    {
    public:
        // Throws std::runtime_error when the file cannot be read as a sound.
        Clip(const Mixer& mixer, const std::string& path);
        ~Clip();
        Clip(const Clip&) = delete;
        Clip& operator=(const Clip&) = delete;

        [[nodiscard]] double Seconds() const noexcept { return seconds_; }

    private:
        friend class Voice;
        MIX_Mixer* mixer_ = nullptr;
        MIX_Audio* audio_ = nullptr;
        double seconds_ = 0.0;
    };

    // Plays one clip, which must outlive it. A clip sounds as many times at once as it has voices.
    class Voice
    {
    public:
        // `loop`: again and again until Stop().
        Voice(const Clip& clip, bool loop);
        ~Voice();
        Voice(const Voice&) = delete;
        Voice& operator=(const Voice&) = delete;

        // From the beginning. The volume is 0 to 1; one octave up plays twice as fast and as high.
        void Play(float volume, float octavesUp);
        void Stop();
        [[nodiscard]] bool IsPlaying() const;

    private:
        MIX_Track* track_ = nullptr;
        bool loop_;
    };

    // A piece of music, read from its file while it plays, over and over.
    class Music
    {
    public:
        // Throws std::runtime_error when the file cannot be read as music.
        Music(const Mixer& mixer, const std::string& path, float volume);
        ~Music();
        Music(const Music&) = delete;
        Music& operator=(const Music&) = delete;

        void SetVolume(float volume); // 0 to 1

    private:
        MIX_Audio* audio_ = nullptr;
        MIX_Track* track_ = nullptr;
    };
}
