#pragma once

#include <string>

struct SDL_Window;
struct SDL_GLContextState;

namespace GalaxyEggbert::Platform
{
    // The game's window and the OpenGL context that draws into it. One at a time, on the main thread.
    //
    // The context is OpenGL ES 3.0 (WebGL 2 in a browser) or desktop OpenGL 3.3, whichever the build
    // prefers (GALAXY_EGGBERT_GRAPHICS in CMakeLists.txt); a desktop computer without the one gets the
    // other. The environment variable GALAXY_GRAPHICS=gles3 or gl33 asks for one and nothing else.
    class Window
    {
    public:
        struct Size
        {
            int width = 0;
            int height = 0;

            friend bool operator==(const Size&, const Size&) = default;
        };

        // Starts SDL's video, makes the window (not shown yet, see Show()) and makes the context current, with MetaGL ready to be
        // called. Throws std::runtime_error with the reason.
        Window(const std::string& title, Size size);
        ~Window();
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        // Once it is known whether to be fullscreen.
        void Show();

        [[nodiscard]] SDL_Window* Handle() const noexcept { return window_; }

        // What the picture is drawn with, and what the mouse is counted in: the same but on dense displays.
        [[nodiscard]] Size PixelSize() const;
        [[nodiscard]] Size ClientSize() const;

        [[nodiscard]] bool IsFullscreen() const noexcept { return fullscreen_; }
        void SetFullscreen(bool fullscreen);
        // The system may leave fullscreen by itself (a browser's Escape); SDL's event tells.
        void NoteFullscreen(bool fullscreen) noexcept { fullscreen_ = fullscreen; }

        // Whether showing a picture waits for the display's next refresh. Not in a browser: it always does.
        [[nodiscard]] bool VerticalSync() const noexcept { return verticalSync_; }
        void SetVerticalSync(bool on);

        // Shows what was drawn.
        void Swap();

        // Android may throw the context away while the game is in the background; SDL then makes another
        // and sends SDL_EVENT_RENDER_DEVICE_RESET. Every GpuResource makes itself again here.
        void OnContextReplaced();

    private:
        [[nodiscard]] bool TryOpen(const std::string& title, Size size, bool gles, std::string& error);
        void Close() noexcept;

        SDL_Window* window_ = nullptr;
        SDL_GLContextState* context_ = nullptr;
        Size windowedSize_;
        bool fullscreen_ = false;
        bool verticalSync_ = false;
    };

    // The language the system prefers, as "cs" or "cs-CZ"; empty when it does not say.
    [[nodiscard]] std::string PreferredLanguage();
    // How many pixels the main display has from top to bottom; 0 when unknown.
    [[nodiscard]] int DisplayHeight();
}
