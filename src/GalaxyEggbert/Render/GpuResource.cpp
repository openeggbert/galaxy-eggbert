#include <GalaxyEggbert/Render/GpuResource.hpp>

namespace GalaxyEggbert::Render
{
    namespace
    {
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
        bool keepsSources = true;
#else
        bool keepsSources = false;
#endif
    }

    void GpuResource::SetKeepsSources(bool keeps) noexcept
    {
        keepsSources = keeps;
    }

    bool GpuResource::KeepsSources() noexcept
    {
        return keepsSources;
    }
}
