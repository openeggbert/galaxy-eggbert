#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ratio>

namespace GalaxyEggbert::App
{
    // When the game moves on. It goes in equal steps (60 a second, more with a higher frame rate): when a
    // frame took longer than a step, the next one catches up with several at once. Unpaced, for tests
    // that run as fast as the computer can, every frame is one step.
    class FrameClock
    {
    public:
        // Whole 0.1 microseconds: steps add up without rounding.
        using Time = std::chrono::duration<std::int64_t, std::ratio<1, 10'000'000>>;
        using Moment = std::chrono::steady_clock::time_point;

        // After a longer pause than this (a window being dragged, a slow disk) the rest is forgotten.
        static constexpr Time kLongestPause = std::chrono::milliseconds(500);

        void SetStep(double seconds) { step_ = std::chrono::round<Time>(std::chrono::duration<double>(seconds)); }
        void SetPaced(bool paced) noexcept { paced_ = paced; }

        [[nodiscard]] double StepSeconds() const { return std::chrono::duration<double>(step_).count(); }

        // Forgets the time that has passed: at the start, and back from the background.
        void Restart(Moment now)
        {
            last_ = now;
        }

        // How long until the next step is due; nothing when it is.
        [[nodiscard]] Time Remaining(Moment now) const
        {
            return paced_ ? std::max(Time::zero(), step_ - (saved_ + std::chrono::duration_cast<Time>(now - last_)))
                          : Time::zero();
        }

        // Adds the time that has passed since the last call: once a frame, before the steps are taken.
        void Advance(Moment now)
        {
            const auto passed = std::chrono::duration_cast<Time>(now - last_);
            last_ += passed;
            saved_ = paced_ ? saved_ + std::min(passed, kLongestPause) : step_;
        }

        // Whether a step is due; it counts as made. One by one, for a step may change how long the next are.
        [[nodiscard]] bool TakeStep()
        {
            if (saved_ < step_)
            {
                return false;
            }
            saved_ -= step_;
            return true;
        }

    private:
        Time step_ = std::chrono::round<Time>(std::chrono::duration<double>(1.0 / 60.0));
        Time saved_{}; // passed but not stepped yet, less than a step
        Moment last_{};
        bool paced_ = true;
    };
}
