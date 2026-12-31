#include <GalaxyEggbert/App/FrameClock.hpp>

#include <chrono>
#include <iostream>

// The game's steps against made-up times: no waiting, no real clock.
namespace
{
    using GalaxyEggbert::App::FrameClock;
    using namespace std::chrono_literals;

    int failures = 0;

    void Check(bool good, const char* what)
    {
        std::cout << (good ? "PASS: " : "FAIL: ") << what << '\n';
        failures += good ? 0 : 1;
    }

    FrameClock::Moment At(std::chrono::nanoseconds time) { return FrameClock::Moment(time); }

    // What a frame at @p now makes.
    int Steps(FrameClock& clock, FrameClock::Moment now)
    {
        int steps = 0;
        for (clock.Advance(now); clock.TakeStep();) ++steps;
        return steps;
    }
}

int main()
{
    {
        FrameClock clock;
        clock.Restart(At(0ns));
        Check(clock.Remaining(At(0ns)) == FrameClock::Time(166667), "a step is 16.6667 ms");
        Check(Steps(clock, At(10ms)) == 0, "nothing is due after 10 ms");
        Check(clock.Remaining(At(10ms)) == FrameClock::Time(66667), "6.6667 ms are left");
        Check(Steps(clock, At(17ms)) == 1, "a step is due after 17 ms");
        Check(Steps(clock, At(34ms)) == 1, "and one after 34 ms");
        Check(Steps(clock, At(100ms)) == 3, "a slow frame is caught up with several steps");
    }
    {
        FrameClock clock;
        clock.Restart(At(0ns));
        Check(Steps(clock, At(10s)) == 29, "of a long pause only half a second is caught up");
        Check(clock.Remaining(At(10s)) > FrameClock::Time::zero(), "and the rest is forgotten");
    }
    {
        FrameClock clock;
        clock.Restart(At(0ns));
        (void)Steps(clock, At(15ms));
        clock.Restart(At(5s));
        Check(Steps(clock, At(5s + 1ms)) == 0, "time in the background does not count");
        Check(Steps(clock, At(5s + 2ms)) == 1, "what was saved before it does");
    }
    {
        FrameClock clock;
        clock.SetStep(1.0 / 120.0);
        clock.Restart(At(0ns));
        int steps = 0;
        for (int frame = 1; frame <= 60; ++frame) steps += Steps(clock, At(frame * 16'666'667ns));
        Check(steps == 119 || steps == 120, "120 steps a second at 60 frames a second");
    }
    {
        FrameClock clock;
        clock.SetPaced(false);
        clock.Restart(At(0ns));
        Check(clock.Remaining(At(0ns)) == FrameClock::Time::zero(), "unpaced, nothing is waited for");
        Check(Steps(clock, At(0ns)) == 1, "and every frame is a step");
        Check(Steps(clock, At(10s)) == 1, "however long it took");
    }
    {
        // The first step sets the player's frame rate: 100 ms are 1 step of 1/60 s and 20 of 1/240 s.
        FrameClock clock;
        clock.Restart(At(0ns));
        clock.Advance(At(100ms));
        int steps = 0;
        double seconds = 0.0;
        while (clock.TakeStep())
        {
            seconds += clock.StepSeconds();
            if (++steps == 1) clock.SetStep(1.0 / 240.0);
        }
        Check(steps == 20 || steps == 21, "a step that changes the length of the next ones: the time stays the same");
        Check(seconds > 0.095 && seconds < 0.105, "and none of it is lost");
    }
    std::cout << (failures == 0 ? "All good.\n" : "Something failed.\n");
    return failures == 0 ? 0 : 1;
}
