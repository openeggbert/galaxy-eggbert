// Plays the game's screens by a script, the same way every time. Put before the program with
// LD_PRELOAD, on a virtual X11 screen; for tools/compare_screens.py, which compiles it:
//
//     c++ -std=c++23 -shared -fPIC -o scripted_player.so tools/scripted_player.cpp -lX11 -lXtst
//
// Two things make a run repeatable. The game's clock stands still and goes on by a sixtieth of a second
// with every picture, however long the picture took. And the keys and the mouse come from inside the
// game's own process, at the picture the script names. Nothing in the game knows of it.
//
// SCRIPT_STEPS names the steps: those of tools/qa_live.sh, but a second is 60 pictures and places are those
// of the 800x480 picture, whatever the window's size. SCRIPT_SHOTS is the folder for the pictures, written
// as the window holds them (PPM).

#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>

#include <dlfcn.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    constexpr long long kSecond = 1'000'000'000;
    constexpr long long kPicture = kSecond / 60 + 1;

    bool OnMainThread()
    {
        static thread_local const bool main = syscall(SYS_gettid) == getpid();
        return main;
    }

    long long now = 0; // the game's clock, in nanoseconds; 0: not started

    long long RealTime()
    {
        timespec time{};
        syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &time);
        return time.tv_sec * kSecond + time.tv_nsec;
    }

    // dlsym itself is replaced below, so it is asked for by its version.
    void* RealSymbol(void* library, const char* name)
    {
        using Lookup = void* (*)(void*, const char*);
        static const auto real = []
        {
            void* found = dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.34");
            return reinterpret_cast<Lookup>(found != nullptr ? found : dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.2.5"));
        }();
        return real(library, name);
    }

    // --- The picture ------------------------------------------------------------------------------

    std::function<void*(const char*)> glFunction;

    template <typename Pointer>
    Pointer Gl(const char* name)
    {
        return reinterpret_cast<Pointer>(glFunction(name));
    }

    void SavePicture(const std::string& path, int width, int height)
    {
        constexpr unsigned kReadFramebuffer = 0x8CA8, kReadBinding = 0x8CAA, kPixelPackBuffer = 0x88EB,
                           kPixelPackBinding = 0x88ED, kPackAlignment = 0x0D05, kPackRowLength = 0x0D02,
                           kRgba = 0x1908, kByte = 0x1401;
        static const auto getInteger = Gl<void (*)(unsigned, int*)>("glGetIntegerv");
        static const auto bindFramebuffer = Gl<void (*)(unsigned, unsigned)>("glBindFramebuffer");
        static const auto bindBuffer = Gl<void (*)(unsigned, unsigned)>("glBindBuffer");
        static const auto pixelStore = Gl<void (*)(unsigned, int)>("glPixelStorei");
        static const auto readPixels = Gl<void (*)(int, int, int, int, unsigned, unsigned, void*)>("glReadPixels");
        int framebuffer = 0, buffer = 0, alignment = 4, rowLength = 0;
        getInteger(kReadBinding, &framebuffer);
        getInteger(kPixelPackBinding, &buffer);
        getInteger(kPackAlignment, &alignment);
        getInteger(kPackRowLength, &rowLength);
        bindFramebuffer(kReadFramebuffer, 0);
        bindBuffer(kPixelPackBuffer, 0);
        pixelStore(kPackAlignment, 1);
        pixelStore(kPackRowLength, 0);
        std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
        readPixels(0, 0, width, height, kRgba, kByte, pixels.data());
        pixelStore(kPackRowLength, rowLength);
        pixelStore(kPackAlignment, alignment);
        bindBuffer(kPixelPackBuffer, static_cast<unsigned>(buffer));
        bindFramebuffer(kReadFramebuffer, static_cast<unsigned>(framebuffer));

        std::ofstream file(path, std::ios::binary);
        file << "P6\n" << width << ' ' << height << "\n255\n";
        for (int y = height - 1; y >= 0; --y) // OpenGL counts from the bottom
            for (int x = 0; x < width; ++x)
                file.write(reinterpret_cast<const char*>(&pixels[(static_cast<std::size_t>(y) * width + x) * 4]), 3);
    }

    // --- The player -------------------------------------------------------------------------------

    class Player
    {
    public:
        Player()
        {
            std::ifstream file(std::getenv("SCRIPT_STEPS"));
            for (std::string line; std::getline(file, line);)
            {
                line = line.substr(0, line.find('#'));
                if (line.find_first_not_of(" \t\r") != std::string::npos) steps_.push_back(line);
            }
            display_ = XOpenDisplay(nullptr);
            if (display_ == nullptr || steps_.empty()) Fail("no display or no steps");
            FindWindow();
        }

        // After each picture, before it is shown.
        void OnPicture()
        {
            while (wait_ == 0)
            {
                if (!later_.empty())
                {
                    auto next = later_.front();
                    later_.pop_front();
                    next();
                }
                else if (!steps_.empty())
                {
                    const std::string step = steps_.front();
                    steps_.pop_front();
                    Do(step);
                }
                else
                {
                    std::printf("scripted player: done\n");
                    std::fflush(nullptr);
                    _exit(0);
                }
            }
            --wait_;
        }

    private:
        [[noreturn]] static void Fail(const std::string& why)
        {
            std::fprintf(stderr, "scripted player: %s\n", why.c_str());
            _exit(3);
        }

        void FindWindow()
        {
            Window root = DefaultRootWindow(display_), parent = 0, *children = nullptr;
            unsigned count = 0;
            XQueryTree(display_, root, &root, &parent, &children, &count);
            int largest = 0;
            for (unsigned i = 0; i < count; ++i)
            {
                XWindowAttributes a{};
                XGetWindowAttributes(display_, children[i], &a);
                if (a.map_state == IsViewable && a.width * a.height > largest)
                {
                    largest = a.width * a.height;
                    window_ = children[i];
                }
            }
            if (children != nullptr) XFree(children);
            if (window_ == 0) Fail("no window");
            Focus();
        }

        void Focus()
        {
            XSetInputFocus(display_, window_, RevertToParent, CurrentTime);
            Deliver();
        }

        // Until the events lie in the game's connection.
        void Deliver()
        {
            XSync(display_, False);
            XSync(display_, False);
            const timespec moment{0, 3'000'000};
            syscall(SYS_nanosleep, &moment, nullptr);
        }

        void Key(const std::string& name, bool down)
        {
            const KeySym symbol = XStringToKeysym(name.c_str());
            const KeyCode code = symbol != NoSymbol ? XKeysymToKeycode(display_, symbol) : 0;
            if (code == 0) Fail("no key " + name);
            XTestFakeKeyEvent(display_, code, down, 0);
            Deliver();
        }

        void Move(int x, int y)
        {
            Window child = 0;
            int rootX = 0, rootY = 0;
            // The 800x480 picture lies in the middle of the window, as large as it fits.
            XWindowAttributes a{};
            XGetWindowAttributes(display_, window_, &a);
            const double scale = std::min(a.width / 800.0, a.height / 480.0);
            x = static_cast<int>(std::lround((a.width - 800 * scale) / 2 + x * scale));
            y = static_cast<int>(std::lround((a.height - 480 * scale) / 2 + y * scale));
            XTranslateCoordinates(display_, window_, DefaultRootWindow(display_), x, y, &rootX, &rootY, &child);
            XTestFakeMotionEvent(display_, -1, rootX, rootY, 0);
            Deliver();
        }

        void Button(bool down)
        {
            XTestFakeButtonEvent(display_, 1, down, 0);
            Deliver();
        }

        void Wait(int pictures) { wait_ = pictures; }

        void PressAndRelease(const std::string& name)
        {
            later_.push_back([this, name] { Key(name, true); Wait(4); });
            later_.push_back([this, name] { Key(name, false); Wait(4); });
        }

        void Do(const std::string& step)
        {
            std::istringstream words(step);
            std::string verb;
            words >> verb;
            if (verb == "sleep")
            {
                double seconds = 0;
                words >> seconds;
                Wait(std::max(1, static_cast<int>(std::lround(seconds * 60))));
            }
            else if (verb == "pictures")
            {
                int count = 1;
                words >> count;
                Wait(std::max(1, count));
            }
            else if (verb == "shot")
            {
                std::string name;
                words >> name;
                XWindowAttributes a{};
                XGetWindowAttributes(display_, window_, &a);
                SavePicture(std::string(std::getenv("SCRIPT_SHOTS")) + "/" + name + ".ppm", a.width, a.height);
            }
            else if (verb == "key")
            {
                for (std::string name; words >> name;) PressAndRelease(name);
            }
            else if (verb == "type")
            {
                std::string text;
                words >> text;
                for (const char letter : text) PressAndRelease(std::string(1, letter));
            }
            else if (verb == "keydown" || verb == "keyup")
            {
                std::string name;
                words >> name;
                Key(name, verb == "keydown");
            }
            else if (verb == "click" || verb == "mousedown" || verb == "move")
            {
                int x = 0, y = 0;
                words >> x >> y;
                Move(x, y);
                Wait(2);
                if (verb != "move") later_.push_back([this] { Button(true); Wait(4); });
                if (verb == "click") later_.push_back([this] { Button(false); Wait(4); });
            }
            else if (verb == "mouseup")
            {
                Button(false);
            }
            else if (verb == "focus")
            {
                Focus();
            }
            else if (verb == "resize")
            {
                unsigned width = 0, height = 0;
                words >> width >> height;
                XResizeWindow(display_, window_, width, height);
                Deliver();
                Wait(4);
            }
            else
            {
                Fail("unknown step: " + step);
            }
        }

        Display* display_ = nullptr;
        Window window_ = 0;
        std::deque<std::string> steps_;
        std::deque<std::function<void()>> later_;
        int wait_ = 1;
    };

    void OnPicture()
    {
        static Player player;
        player.OnPicture();
        now += kPicture;
    }

    void (*swapGlx)(Display*, Window) = nullptr;
    unsigned (*swapEgl)(void*, void*) = nullptr;

    void SwapGlx(Display* display, Window window)
    {
        OnPicture();
        swapGlx(display, window);
    }

    unsigned SwapEgl(void* display, void* surface)
    {
        OnPicture();
        return swapEgl(display, surface);
    }

    using Function = void (*)();
    Function (*glxAddress)(const unsigned char*) = nullptr;

    // SDL asks GLX itself for GLX's own functions.
    Function GlxAddress(const unsigned char* name)
    {
        const Function found = glxAddress(name);
        if (found == nullptr || std::strcmp(reinterpret_cast<const char*>(name), "glXSwapBuffers") != 0) return found;
        swapGlx = reinterpret_cast<decltype(swapGlx)>(found);
        glFunction = [](const char* n)
        { return reinterpret_cast<void*>(glxAddress(reinterpret_cast<const unsigned char*>(n))); };
        return reinterpret_cast<Function>(&SwapGlx);
    }

    int Sleep(const timespec* time, bool until)
    {
        const long long asked = time->tv_sec * kSecond + time->tv_nsec;
        now = until ? std::max(now, asked) : now + asked;
        return 0;
    }
}

extern "C"
{
    // SDL finds the function that shows a picture by its name.
    void* dlsym(void* library, const char* name) noexcept
    {
        void* found = RealSymbol(library, name);
        if (found == nullptr) return found;
        if (std::strcmp(name, "glXGetProcAddressARB") == 0)
        {
            glxAddress = reinterpret_cast<decltype(glxAddress)>(found);
            return reinterpret_cast<void*>(&GlxAddress);
        }
        if (std::strcmp(name, "eglSwapBuffers") == 0)
        {
            swapEgl = reinterpret_cast<decltype(swapEgl)>(found);
            const auto address = reinterpret_cast<void* (*)(const char*)>(RealSymbol(library, "eglGetProcAddress"));
            glFunction = [address](const char* n) { return address(n); };
            return reinterpret_cast<void*>(&SwapEgl);
        }
        return found;
    }

    int clock_gettime(clockid_t clock, timespec* time) noexcept
    {
        const bool steady = clock == CLOCK_MONOTONIC || clock == CLOCK_MONOTONIC_RAW;
        if (!steady || !OnMainThread()) return static_cast<int>(syscall(SYS_clock_gettime, clock, time));
        if (now == 0) now = RealTime();
        now += 100; // so that whoever only waits for the time gets there
        time->tv_sec = now / kSecond;
        time->tv_nsec = now % kSecond;
        return 0;
    }

    int nanosleep(const timespec* time, timespec* left)
    {
        if (!OnMainThread() || now == 0) return static_cast<int>(syscall(SYS_nanosleep, time, left));
        return Sleep(time, false);
    }

    int clock_nanosleep(clockid_t clock, int flags, const timespec* time, timespec* left)
    {
        if (!OnMainThread() || now == 0) return static_cast<int>(syscall(SYS_clock_nanosleep, clock, flags, time, left));
        return Sleep(time, (flags & TIMER_ABSTIME) != 0);
    }
}
