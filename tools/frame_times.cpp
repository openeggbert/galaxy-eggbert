// Writes down when a program showed each of its pictures and how much memory it had taken. Put before the
// unchanged program with LD_PRELOAD; for tools/measure_builds.py, which compiles it:
//
//     c++ -std=c++23 -shared -fPIC -o frame_times.so tools/frame_times.cpp
//
// FRAME_TIMES names the file: a line for each picture, the seconds since the program was started, and
// at the end "memory <kilobytes>", the most it ever had. For SDL's EGL window drivers, "offscreen" too.

#include <dlfcn.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
    double Now()
    {
        timespec time{};
        clock_gettime(CLOCK_MONOTONIC, &time);
        return static_cast<double>(time.tv_sec) + static_cast<double>(time.tv_nsec) * 1e-9;
    }

    const double started = Now();

    struct Times
    {
        std::vector<double> pictures;

        Times() { pictures.reserve(200000); }
        ~Times()
        {
            const char* path = std::getenv("FRAME_TIMES");
            if (path == nullptr || pictures.empty()) return;
            std::FILE* file = std::fopen(path, "w");
            for (const double at : pictures) std::fprintf(file, "%.6f\n", at);
            rusage usage{};
            getrusage(RUSAGE_SELF, &usage);
            std::fprintf(file, "memory %ld\n", usage.ru_maxrss);
            std::fclose(file);
        }
    };

    Times& All()
    {
        static Times times;
        return times;
    }

    unsigned (*swap)(void*, void*) = nullptr;

    unsigned Swap(void* display, void* surface)
    {
        const unsigned result = swap(display, surface);
        All().pictures.push_back(Now() - started);
        return result;
    }
}

extern "C" void* dlsym(void* library, const char* name) noexcept
{
    using Lookup = void* (*)(void*, const char*);
    static const auto real = reinterpret_cast<Lookup>(dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.34"));
    void* found = real(library, name);
    if (found == nullptr || std::strcmp(name, "eglSwapBuffers") != 0) return found;
    swap = reinterpret_cast<decltype(swap)>(found);
    return reinterpret_cast<void*>(&Swap);
}
