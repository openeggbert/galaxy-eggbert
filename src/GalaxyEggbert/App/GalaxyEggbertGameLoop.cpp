// GalaxyEggbertGame's main loop: the window's events, the steps that are due, the picture.

#include "GalaxyEggbertGame.hpp"

#include <SDL3/SDL.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

#include <chrono>
#include <utility>

namespace GalaxyEggbert::App
{
    void GalaxyEggbertGame::Run()
    {
        // SDL tells a phone's game that it goes into the background only this way: the system may stop it
        // at once afterwards.
        SDL_AddEventWatch(
            [](void* self, SDL_Event* event)
            {
                static_cast<GalaxyEggbertGame*>(self)->HandleBackgroundEvent(*event);
                return true;
            },
            this);
        window_.Show();
        LoadContent();
        active_ = true;
        clock_.Restart(std::chrono::steady_clock::now());
        running_ = true;
#if defined(__EMSCRIPTEN__)
        // A browser calls the game for each picture, from after main() on.
        emscripten_set_main_loop_arg(
            [](void* self)
            {
                auto& game = *static_cast<GalaxyEggbertGame*>(self);
                if (!game.RunFrame())
                {
                    emscripten_cancel_main_loop();
                    game.OnExiting();
                }
            },
            this, 0, false);
#else
        while (RunFrame())
        {
        }
        OnExiting();
#endif
    }

    bool GalaxyEggbertGame::RunFrame()
    {
#if !defined(__EMSCRIPTEN__)
        while (suspended_ && running_)
        {
            SDL_Event event;
            if (SDL_WaitEventTimeout(&event, 100))
            {
                HandleEvent(event);
            }
        }
        if (const auto wait = clock_.Remaining(std::chrono::steady_clock::now()); wait > FrameClock::Time::zero())
        {
            SDL_DelayPrecise(static_cast<Uint64>(std::chrono::nanoseconds(wait).count()));
        }
#endif
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            HandleEvent(event);
        }
        if (suspended_)
        {
            return running_; // just gone into the background: SDL has put OpenGL away already
        }
        if (std::exchange(windowResized_, false))
        {
            const auto size = window_.PixelSize();
            device_.ResizeWindow(size.width, size.height);
        }
        input_.Update();

        bool draw = false;
        clock_.Advance(std::chrono::steady_clock::now());
        while (running_ && clock_.TakeStep())
        {
            drawSuppressed_ = false;
            Update(clock_.StepSeconds());
            draw = draw || !drawSuppressed_;
        }
        // Fullscreen and switched away from: there is no picture to show.
        const bool hidden = window_.IsFullscreen() && !active_;
        // Nor while a browser has taken OpenGL away: what waits for a picture (a world's thumbnail) goes on waiting.
        if (draw && running_ && !hidden && device_.CanDraw())
        {
            Draw();
            device_.Present();
            window_.Swap();
        }
        return running_;
    }

    void GalaxyEggbertGame::HandleEvent(const SDL_Event& event)
    {
        switch (event.type)
        {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                Exit();
                break;
#if !defined(__ANDROID__) // there the game is away only when it is in the background
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                SetActive(false);
                break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
                SetActive(true);
                break;
#endif
            case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                window_.NoteFullscreen(true);
                break;
            case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                window_.NoteFullscreen(false);
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                windowResized_ = true; // done in RunFrame(): in the background there is no OpenGL
                break;
            case SDL_EVENT_RENDER_DEVICE_RESET:
                window_.OnContextReplaced();
                break;
            default:
                break;
        }
        input_.HandleEvent(event);
    }

    void GalaxyEggbertGame::HandleBackgroundEvent(const SDL_Event& event)
    {
        switch (event.type)
        {
            case SDL_EVENT_TERMINATING:
                Exit();
                break;
            case SDL_EVENT_WILL_ENTER_BACKGROUND:
                suspended_ = true;
                SetActive(false);
                break;
            case SDL_EVENT_DID_ENTER_FOREGROUND:
                suspended_ = false;
                clock_.Restart(std::chrono::steady_clock::now());
                SetActive(true);
                break;
            default:
                break;
        }
    }

    void GalaxyEggbertGame::SetActive(bool active)
    {
        if (active == active_)
        {
            return;
        }
        active_ = active;
        if (!active)
        {
            OnDeactivated();
        }
    }
}
