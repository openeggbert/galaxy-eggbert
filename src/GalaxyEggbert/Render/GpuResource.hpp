#pragma once

#include <metagl/metagl.hpp>

namespace GalaxyEggbert::Render
{
    // Anything that lives on the graphics card. A phone may take the card's memory away while the game
    // is in the background, a browser at any time ("context loss"): OpenGL then forgets every object.
    // MetaGL tells each resource, which drops its dead object numbers and later makes them again.
    //
    // Rules for a derived class: create its OpenGL objects in OnContextRestored() (its constructor calls
    // that too) and only while CanUseGl(); delete them in its destructor, also only while CanUseGl().
    class GpuResource : private metagl::ContextListener
    {
    public:
        // Whether resources keep what they were made from in ordinary memory, to make themselves again.
        // On by default where the card can be lost (Android, the web); set it before the first resource.
        static void SetKeepsSources(bool keeps) noexcept;
        [[nodiscard]] static bool KeepsSources() noexcept;

    protected:
        GpuResource() { metagl::AddContextListener(this); }
        GpuResource(const GpuResource&) : GpuResource() {}
        GpuResource& operator=(const GpuResource&) noexcept { return *this; }
        ~GpuResource() override { metagl::RemoveContextListener(this); }

        // False while the card is lost: no OpenGL function may be called then.
        [[nodiscard]] static bool CanUseGl() noexcept
        {
            return metagl::IsInitialized() && !metagl::IsContextLost();
        }

        void OnContextLost() override = 0;
        void OnContextRestored() override = 0;
    };
}
