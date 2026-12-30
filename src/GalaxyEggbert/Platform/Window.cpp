#include <GalaxyEggbert/Platform/Window.hpp>

#include <SDL3/SDL.h>
#include <metagl/metagl.hpp>

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace GalaxyEggbert::Platform
{
    namespace
    {
        void* LoadGlFunction(const char* name)
        {
            return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
        }

        void SetHints()
        {
            // Android's back button comes as a key (Input/InputDevices.cpp) instead of closing the game.
            SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
            // Linux: the other way to look for gamepads stops the game for over a second at the start.
            if (SDL_GetHint(SDL_HINT_JOYSTICK_LINUX_CLASSIC) == nullptr)
            {
                SDL_SetHint(SDL_HINT_JOYSTICK_LINUX_CLASSIC, "1");
            }
            if (SDL_GetHint(SDL_HINT_ORIENTATIONS) == nullptr)
            {
                SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
            }
        }

        void SetContextAttributes(bool gles)
        {
            SDL_GL_ResetAttributes();
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, gles ? 0 : 3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                                gles ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
            SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
            SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
            SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
            SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
            // The window itself needs no depth: the game draws into Render::Device's own picture.
            SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
            SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
            SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        }
    }

    Window::Window(const std::string& title, Size size) : windowedSize_(size)
    {
        SetHints();
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        {
            throw std::runtime_error(std::string("The display could not be opened: ") + SDL_GetError());
        }
        std::string error;
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
        const bool open = TryOpen(title, size, true, error);
#else
#if defined(GALAXY_EGGBERT_PREFERS_GL33)
        const bool preferGles = false;
#else
        const bool preferGles = true;
#endif
        const char* wanted = std::getenv("GALAXY_GRAPHICS");
        const std::string_view only = wanted != nullptr ? wanted : "";
        bool open = false;
        if (only == "gles3" || only == "gl33")
        {
            open = TryOpen(title, size, only == "gles3", error);
        }
        else
        {
            open = TryOpen(title, size, preferGles, error) || TryOpen(title, size, !preferGles, error);
        }
#endif
        if (!open)
        {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            throw std::runtime_error("The graphics driver does not offer the OpenGL the game needs (OpenGL 3.3 or OpenGL ES 3.0):" +
                                     error);
        }
        const metagl::Capabilities& card = metagl::GetCapabilities();
        std::cout << "GalaxyEggbert: " << card.version_string << ", " << card.renderer << "." << std::endl;
        SetVerticalSync(true);
    }

    Window::~Window()
    {
        Close();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    bool Window::TryOpen(const std::string& title, Size size, bool gles, std::string& error)
    {
        const auto fail = [&]
        {
            error += std::string("\n  ") + (gles ? "OpenGL ES 3.0: " : "OpenGL 3.3: ") + SDL_GetError();
            Close();
            return false;
        };
        // The attributes first: the window is made to fit them.
        SetContextAttributes(gles);
        SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN;
#if defined(__EMSCRIPTEN__)
        flags |= SDL_WINDOW_RESIZABLE; // as large as the page (cmake/web/shell.html), whatever is asked for
#endif
        window_ = SDL_CreateWindow(title.c_str(), size.width, size.height, flags);
        if (window_ == nullptr)
        {
            return fail();
        }
        context_ = SDL_GL_CreateContext(window_);
        if (context_ == nullptr || !SDL_GL_MakeCurrent(window_, context_))
        {
            return fail();
        }
        if (!metagl::Initialize(&LoadGlFunction))
        {
            SDL_SetError("the driver lacks some of its functions");
            return fail();
        }
#if defined(__EMSCRIPTEN__)
        metagl::InstallEmscriptenContextLossCallbacks();
#endif
        return true;
    }

    void Window::Close() noexcept
    {
        if (context_ != nullptr)
        {
            SDL_GL_DestroyContext(context_);
            context_ = nullptr;
        }
        if (window_ != nullptr)
        {
            SDL_DestroyWindow(window_);
            window_ = nullptr;
        }
    }

    void Window::Show()
    {
        SDL_ShowWindow(window_);
    }

    Window::Size Window::PixelSize() const
    {
        Size size;
        SDL_GetWindowSizeInPixels(window_, &size.width, &size.height);
        return size;
    }

    Window::Size Window::ClientSize() const
    {
        Size size;
        SDL_GetWindowSize(window_, &size.width, &size.height);
        return size;
    }

    void Window::SetFullscreen(bool fullscreen)
    {
        if (fullscreen == fullscreen_)
        {
            return;
        }
        if (fullscreen)
        {
            // The display is switched to the smallest of its sizes that holds the game's window, or the
            // desktop's size is kept when it has no other to offer (always on Android and the web).
            const SDL_DisplayMode* mode = nullptr;
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
            SDL_DisplayMode closest{};
            if (SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(window_), windowedSize_.width,
                                                    windowedSize_.height, 0.0f, false, &closest))
            {
                mode = &closest;
            }
#endif
            SDL_SetWindowFullscreenMode(window_, mode);
        }
        if (!SDL_SetWindowFullscreen(window_, fullscreen))
        {
            std::cerr << "GalaxyEggbert: cannot " << (fullscreen ? "enter" : "leave") << " fullscreen: " << SDL_GetError()
                      << std::endl;
            return;
        }
        fullscreen_ = fullscreen;
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
        if (!fullscreen)
        {
            SDL_SyncWindow(window_);
            SDL_SetWindowSize(window_, windowedSize_.width, windowedSize_.height);
            SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        }
#endif
    }

    void Window::SetVerticalSync(bool on)
    {
        verticalSync_ = on;
#if !defined(__EMSCRIPTEN__)
        if (!SDL_GL_SetSwapInterval(on ? 1 : 0))
        {
            std::cerr << "GalaxyEggbert: the driver decides about vertical sync itself: " << SDL_GetError() << std::endl;
        }
#endif
    }

    void Window::Swap()
    {
        SDL_GL_SwapWindow(window_);
    }

    void Window::OnContextReplaced()
    {
        context_ = SDL_GL_GetCurrentContext();
        metagl::NotifyContextLost();
        if (!metagl::RestoreCurrentContext(&LoadGlFunction))
        {
            throw std::runtime_error("The graphics card did not come back after the game was in the background.");
        }
        SetVerticalSync(verticalSync_);
    }

    std::string PreferredLanguage()
    {
        std::string language;
        int count = 0;
        if (SDL_Locale** locales = SDL_GetPreferredLocales(&count))
        {
            if (count > 0 && locales[0]->language != nullptr)
            {
                language = locales[0]->language;
                if (locales[0]->country != nullptr)
                {
                    language += std::string("-") + locales[0]->country;
                }
            }
            SDL_free(locales);
        }
        return language;
    }

    int DisplayHeight()
    {
        const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
        return mode != nullptr ? mode->h : 0;
    }
}
