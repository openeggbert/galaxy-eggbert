#pragma once

#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Paint.hpp>

#include <array>
#include <vector>

namespace GalaxyEggbert::Render
{
    class Texture;

    // A light from far away, as the sun's.
    struct Light
    {
        bool on = false;
        Math::Vec3 direction{0.0f, -1.0f, 0.0f}; // where its rays go, of length 1
        Math::Vec3 diffuse{1.0f, 1.0f, 1.0f};
        Math::Vec3 specular; // the shine it makes
    };

    // The colour far things fade to, from `start` to `end` in front of the camera.
    struct Fog
    {
        bool on = false;
        float start = 0.0f;
        float end = 1.0f;
        Math::Vec3 color;
    };

    // The standard look: a texture, a colour, simple lights and fog. Everything the game draws at the
    // effect levels without shaders of its own, and every flat picture (HUD, menus, editor).
    //
    // A drawn colour is multiplied by its alpha here (`alpha`), so a see-through material usually goes
    // with Blend::Premultiplied.
    class Material final : public Paint
    {
    public:
        const Texture* texture = nullptr; // the caller keeps it alive; nullptr: just the colour
        bool vertexColors = false;        // the mesh's own colours, where it has them
        Math::Vec3 diffuse{1.0f, 1.0f, 1.0f};
        Math::Vec3 emissive; // light of its own
        float alpha = 1.0f;
        Fog fog;

        // Parts of the texture with less alpha than this (0 to 255) are not drawn at all; 0: all are.
        int leastAlpha = 0;

        // Lit at the corners and mixed between them. Without it `diffuse` is the colour.
        bool lit = false;
        Math::Vec3 ambient;
        std::array<Light, 2> lights;
        Math::Vec3 specular;
        float specularPower = 16.0f;

        // For a Skinned mesh, one matrix a bone, at most kMostBones.
        static constexpr std::size_t kMostBones = 72;
        std::vector<Math::Mat4> bones;

        void Use(Device& device, VertexLayout layout, bool lines) override;
    };
}
