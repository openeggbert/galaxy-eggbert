#pragma once

#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Render/VertexLayout.hpp>

namespace GalaxyEggbert::Render
{
    class Device;

    // What a mesh is drawn with: the game's standard Material, or a Shader of its own. Both turn the
    // mesh's places into the screen's by the same three matrices.
    class Paint
    {
    public:
        Math::Mat4 world = Math::Mat4::Identity();      // the mesh's own space to the world's
        Math::Mat4 view = Math::Mat4::Identity();       // the world's to the camera's
        Math::Mat4 projection = Math::Mat4::Identity(); // the camera's to the screen's

        // Makes the graphics card use it for the next draw of a mesh of this layout.
        virtual void Use(Device& device, VertexLayout layout, bool lines) = 0;

    protected:
        Paint() = default;
        ~Paint() = default; // never deleted through this class
        Paint(const Paint&) = default;
        Paint& operator=(const Paint&) = default;
    };
}
