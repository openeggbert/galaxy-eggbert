// WorldRenderer's effects layer (SceneEffects; the Setup's "3D effects"): the fog on every
// material, the soft shadows on the ground, the particles. Off, nothing here draws and the fog is
// switched off again, so the world comes out exactly as without the layer.

#include <GalaxyEggbert/Game/WorldRenderer.hpp>

#include <GalaxyEggbert/Game/TexturedMesh.hpp>

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Image.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/Mesh.hpp>
#include <GalaxyEggbert/Render/MeshData.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>
#include <GalaxyEggbert/Render/VertexLayout.hpp>

#include <GalaxyEggbert/Game/BlockModels.hpp>
#include <GalaxyEggbert/Game/TerrainRenderer.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace GalaxyEggbert::Game
{
    namespace
    {
        using Math::Color;
        using Math::Mat4;
        using Math::Vec2;
        using Math::Vec3;

        void SetFog(Render::Material* material, const SceneEffects& effects)
        {
            if (material == nullptr)
            {
                return;
            }
            material->fog.on = effects.enabled;
            if (effects.enabled)
            {
                material->fog.color = effects.fogColor;
                material->fog.start = effects.fogStart;
                material->fog.end = effects.fogEnd;
            }
        }

        Render::MeshBuilder ColoredQuadBuilder()
        {
            return Render::MeshBuilder({.colors = true});
        }

        std::unique_ptr<Render::Mesh> UploadColored(const Render::MeshData& mesh)
        {
            return std::make_unique<Render::Mesh>(mesh, Render::VertexLayout::PositionColorTexture);
        }
    }

    void WorldRenderer::ApplyFog(Render::Device&, const SceneFrame& frame, const WorldRenderAssets& assets)
    {
        // The far world fades into the colour of the world's own sky (its background picture), as the
        // distance haze of a 1998 3D game; the background itself stays as it is.
        const auto& effects = frame.effects;
        SetFog(assets.terrain, effects);
        SetFog(assets.grass, effects);
        SetFog(assets.cubes, effects);
        SetFog(assets.models, effects);
        SetFog(assets.element, effects);
        SetFog(assets.objectM, effects);
        SetFog(assets.explo, effects);
        SetFog(assets.blupi, effects);
        SetFog(assets.blupi1, effects);
        SetFog(assets.bigDecor, effects);
        SetFog(&m_decalMaterial, effects);
    }

    void WorldRenderer::DrawShadows(Render::Device& device, const SceneFrame& frame)
    {
        // Soft round shadows on the ground under Blupi and the objects, thrown a little away from the
        // sun (TerrainLighting.hpp's light) and paler the higher what throws them is; drawn over the
        // opaque terrain before the models, depth tested but not written.
        if (frame.effects.shadows.empty())
        {
            return;
        }
        if (m_shadowTexture.Empty())
        {
            constexpr int kSize = 64;
            Render::Image picture(kSize, kSize);
            for (int y = 0; y < kSize; ++y)
            {
                for (int x = 0; x < kSize; ++x)
                {
                    const float dx = (static_cast<float>(x) + 0.5f) / kSize * 2.0f - 1.0f;
                    const float dy = (static_cast<float>(y) + 0.5f) / kSize * 2.0f - 1.0f;
                    const float r = std::sqrt(dx * dx + dy * dy);
                    // Dark in the middle, a soft rim (smoothstep from 0.45 to 1).
                    const float t = std::clamp((r - 0.45f) / 0.55f, 0.0f, 1.0f);
                    const float alpha = 1.0f - t * t * (3.0f - 2.0f * t);
                    picture.At(x, y) = Color(0, 0, 0, static_cast<int>(std::lround(alpha * 255.0f)));
                }
            }
            m_shadowTexture = Render::Texture(picture);
            m_shadowMaterial.vertexColors = true;
            m_shadowMaterial.texture = &m_shadowTexture;
        }
        auto mesh = ColoredQuadBuilder();
        constexpr float kLift = 0.015f; // a hair over the ground, against depth fighting
        const bool mapped = m_scene.ShadowMapped();
        for (const auto& shadow : frame.effects.shadows)
        {
            if (mapped)
            {
                continue; // models and sprites throw their real shadows (the shadow map)
            }
            const float alpha = std::clamp(shadow.strength, 0.0f, 1.0f);
            mesh.SetColor(Color(255, 255, 255, static_cast<int>(std::lround(alpha * 255.0f))));
            // Lying on the ground: right along +X, up along -Z (its front faces +Y).
            mesh.AddBillboard(shadow.center + Vec3(0.0f, kLift, 0.0f), Vec2(shadow.radius * 2.0f, shadow.radius * 2.0f),
                              Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, -1.0f));
        }
        if (mesh.Mesh().Empty())
        {
            return;
        }
        m_shadowMesh = UploadColored(mesh.Mesh());
        m_shadowMaterial.view = frame.camera.view;
        m_shadowMaterial.projection = frame.camera.projection;
        m_shadowMaterial.world = Mat4::Identity();
        device.state.blend = Render::Blend::Alpha;
        device.state.depth = Render::Depth::ReadOnly;
        device.state.cull = Render::Cull::BackFaces;
        m_shadowMesh->Draw(device, m_shadowMaterial);
        device.state.depth = Render::Depth::ReadWrite;
        device.state.blend = Render::Blend::Opaque;
    }

    void WorldRenderer::RenderShadowMap(Render::Device& device, const SceneFrame& frame,
                                        const WorldRenderAssets& assets)
    {
        if (!frame.world || !frame.effects.shadowMap || !m_scene.Prepare())
        {
            m_scene.DropShadowMap(); // none this frame (a lower level): the shaders must not read the last
            return;
        }
        // The billboards' shadows: each sprite stood upright across the sun's way (its silhouette, its
        // clear texels cut away), so a sprite throws its own shape onto the ground.
        const Vec3 sun = SceneShaders::SunDirection();
        Vec3 across(-sun.z, 0.0f, sun.x);
        const float acrossLength = std::sqrt(across.x * across.x + across.z * across.z);
        across = acrossLength > 0.001f ? across * (1.0f / acrossLength) : Vec3(1.0f, 0.0f, 0.0f);
        std::vector<std::pair<const Render::Texture*, Render::MeshData>> sprites;
        const auto addSprites = [&](const Render::Material* material, const std::vector<SceneQuad>& quads) {
            if (material == nullptr || material->texture == nullptr || quads.empty())
            {
                return;
            }
            auto mesh = ColoredQuadBuilder();
            for (const auto& quad : quads)
            {
                mesh.AddBillboard(quad.center, quad.size, across, Vec3(0.0f, 1.0f, 0.0f), quad.uv);
            }
            sprites.emplace_back(material->texture, mesh.Take());
        };
        for (const auto& batch : frame.billboards)
        {
            addSprites(SheetMaterial(batch.sheet, assets), batch.quads);
        }
        addSprites(assets.objectM, frame.marine);

        const auto& focus = frame.camera.target;
        // The far cascade every third frame (its shadows lie far off and change slowly); the near one
        // every frame. Every frame for the captures (SceneEffects::steadyShadows): which frames are drawn
        // depends on the machine's speed.
        const bool farDue = frame.effects.steadyShadows || m_shadowFrame++ % 3 == 0 || !m_scene.ShadowMapped();
        for (int cascade = 0; cascade < static_cast<int>(SceneShaders::kCascades); ++cascade)
        {
            if (cascade > 0 && !farDue)
            {
                break;
            }
            m_scene.BeginShadowPass(device, frame, cascade);
            if (!m_scene.Casting())
            {
                break;
            }
            device.state.blend = Render::Blend::Opaque;
            device.state.depth = Render::Depth::ReadWrite;
            // Both sides: the terrain's meshes hold only its open faces, a model may be open too.
            device.state.cull = Render::Cull::None;
            auto& solid = m_scene.DepthSolid();
            auto& cutout = m_scene.DepthCutout();
            if (frame.terrain && assets.terrainRenderer != nullptr && assets.terrain != nullptr)
            {
                if (auto* texture = assets.terrain->texture)
                {
                    cutout.SetTexture(device, 0, *texture);
                }
                solid.world = Mat4::Identity();
                cutout.world = Mat4::Identity();
                assets.terrainRenderer->DrawShadowCasters(device, solid, cutout);

                // The lifts and crates.
                auto cubes = MakeLitTexturedMeshBuilder();
                for (const auto& cube : frame.cubes)
                {
                    AddCenteredBox(cubes, cube.center, cube.size, cube.faces);
                }
                if (!cubes.Mesh().Empty())
                {
                    UploadLitTexturedMesh(cubes.Mesh())->Draw(device, solid);
                }
            }
            for (const auto& [texture, mesh] : sprites)
            {
                cutout.SetTexture(device, 0, *texture);
                UploadColored(mesh)->Draw(device, cutout);
            }
            // The models near enough to throw a shadow into this cascade.
            const float reach = cascade == 0 ? 32.0f : 110.0f;
            const auto cast = [&](const SceneModel& model) {
                if (model.model == nullptr || model.translucent)
                {
                    return;
                }
                const auto at = model.world.Translation();
                const float dx = at.x - focus.x, dy = at.y - focus.y, dz = at.z - focus.z;
                if (dx * dx + dy * dy + dz * dz > reach * reach)
                {
                    return;
                }
                model.model->Pose(model.clip, model.seconds, model.loop, m_bones);
                auto* caster = m_scene.SkinnedCaster(m_bones, model.world);
                if (caster == nullptr)
                {
                    return;
                }
                for (const auto& part : model.model->Parts())
                {
                    if (model.sawSeconds >= 0.0f && !IsVisibleSawPart(part.name, model.sawSeconds))
                    {
                        continue;
                    }
                    if (model.boothFrontOnly && IsBoothBodyPart(part.name))
                    {
                        continue;
                    }
                    part.mesh->Draw(device, *caster);
                }
            };
            if (assets.models != nullptr)
            {
                for (const auto* models : {&frame.opaqueModels, &frame.objectModels, &frame.translucentModels})
                {
                    for (const auto& model : *models)
                    {
                        cast(model); // the translucent ones throw none (cast() skips them)
                    }
                }
            }
        }
        m_scene.EndShadowPass(device);
        device.state.cull = Render::Cull::BackFaces;
    }

    bool WorldRenderer::DrawGeometry(Render::Device& device, const SceneFrame& frame, const WorldRenderAssets& assets)
    {
        // Ultra's geometry pass (UltraFinish.hpp): the terrain, the lifts and crates, the water (a mirror)
        // and the solid models, as the shadow map draws them but from the camera; the billboards and the
        // translucent models are not in it.
        if (!frame.world || !frame.effects.ultra || !m_scene.BeginGeometry(frame))
        {
            return false;
        }
        device.state.blend = Render::Blend::Opaque;
        device.state.depth = Render::Depth::ReadWrite;
        device.state.cull = Render::Cull::None;
        auto& solid = m_scene.GeometrySolid();
        auto& cutout = m_scene.GeometryCutout();
        if (frame.terrain && assets.terrainRenderer != nullptr && assets.terrain != nullptr)
        {
            if (auto* texture = assets.terrain->texture)
            {
                cutout.SetTexture(device, 0, *texture);
            }
            // The terrain with its surface map (a mirror where smooth or metal), when Ultra has it.
            if (assets.ultra != nullptr && assets.ultra->terrainSurface != nullptr)
            {
                auto& colored = m_scene.GeometryOccluded();
                auto& plain = m_scene.GeometryLit();
                colored.SetTexture(device, 4, *assets.ultra->terrainSurface);
                plain.SetTexture(device, 4, *assets.ultra->terrainSurface);
                device.state.samplers[4] = Render::Sampler::LinearWrap;
                assets.terrainRenderer->DrawGeometryPass(device, colored, plain, cutout);
            }
            else
            {
                assets.terrainRenderer->DrawShadowCasters(device, solid, cutout);
            }
            auto cubes = MakeLitTexturedMeshBuilder();
            for (const auto& cube : frame.cubes)
            {
                AddCenteredBox(cubes, cube.center, cube.size, cube.faces);
            }
            if (!cubes.Mesh().Empty())
            {
                UploadLitTexturedMesh(cubes.Mesh())->Draw(device, solid);
            }
            auto& water = m_scene.GeometryWater();
            water.SetFloat("uReflect", 0.85f);
            assets.terrainRenderer->DrawWater(device, water);
            water.SetFloat("uReflect", 0.0f);
        }
        const auto& eye = frame.camera.position;
        const auto draw = [&](const SceneModel& model) {
            if (model.model == nullptr || model.translucent)
            {
                return;
            }
            const auto at = model.world.Translation();
            const float dx = at.x - eye.x, dy = at.y - eye.y, dz = at.z - eye.z;
            if (dx * dx + dy * dy + dz * dz > 150.0f * 150.0f)
            {
                return;
            }
            model.model->Pose(model.clip, model.seconds, model.loop, m_bones);
            auto* shader = m_scene.SkinnedGeometry(m_bones, model.world);
            if (shader == nullptr)
            {
                return;
            }
            for (const auto& part : model.model->Parts())
            {
                if ((model.sawSeconds >= 0.0f && !IsVisibleSawPart(part.name, model.sawSeconds)) ||
                    (model.boothFrontOnly && IsBoothBodyPart(part.name)))
                {
                    continue;
                }
                DrawModelPart(device, *shader, part, true); // smoother, as the main pass will draw it
            }
        };
        if (assets.models != nullptr)
        {
            for (const auto* models : {&frame.opaqueModels, &frame.objectModels})
            {
                for (const auto& model : *models)
                {
                    draw(model);
                }
            }
        }
        device.state.cull = Render::Cull::BackFaces;
        return true;
    }

    void WorldRenderer::DrawParticles(Render::Device& device, const SceneFrame& frame,
                                      const WorldRenderAssets& assets)
    {
        // The explosions, splashes and sparks as particles: pieces of their own sprites, each its own
        // tint and fade (vertex colour), over the billboards, depth tested, not written.
        if (frame.effects.particles.empty())
        {
            return;
        }
        if (m_particleMeshes.size() < frame.effects.particles.size())
        {
            m_particleMeshes.resize(frame.effects.particles.size());
        }
        device.state.depth = Render::Depth::ReadOnly;
        for (std::size_t i = 0; i < frame.effects.particles.size(); ++i)
        {
            const auto& batch = frame.effects.particles[i];
            auto* material = SheetMaterial(batch.sheet, assets);
            if (material == nullptr || batch.quads.empty())
            {
                continue;
            }
            const auto build = [&batch](const float* glow)
            {
                auto mesh = ColoredQuadBuilder();
                for (const auto& quad : batch.quads)
                {
                    if (glow != nullptr && quad.glow != *glow) continue;
                    mesh.SetColor(quad.color);
                    mesh.AddBillboard(quad.center, quad.size, quad.right, quad.up, quad.uv, quad.rotation);
                }
                return mesh;
            };
            if (m_scene.UltraParticles())
            {
                // Ultra: lit as the rest, what shines (a fire, sparks, stars) apart above white.
                std::vector<float> glows;
                for (const auto& quad : batch.quads)
                    if (std::find(glows.begin(), glows.end(), quad.glow) == glows.end()) glows.push_back(quad.glow);
                std::sort(glows.begin(), glows.end());
                for (const float glow : glows)
                {
                    const auto mesh = build(&glow);
                    if (mesh.Mesh().Empty()) continue;
                    // Their light from around: the group's mean (a burst stands in one place).
                    Vec3 gi(0.0f, 0.0f, 0.0f);
                    int count = 0;
                    for (const auto& quad : batch.quads)
                        if (quad.glow == glow) { gi = gi + quad.gi; ++count; }
                    m_glowMeshes.push_back(UploadColored(mesh.Mesh()));
                    m_glowMeshes.back()->Draw(device, *m_scene.UltraParticleWith(device, material->texture, glow,
                                                                                 gi / static_cast<float>(std::max(count, 1))));
                }
                continue;
            }
            m_particleMeshes[i] = UploadColored(build(nullptr).Mesh());
            material->view = frame.camera.view;
            material->projection = frame.camera.projection;
            material->world = Mat4::Identity();
            const bool vertexColors = material->vertexColors;
            material->vertexColors = true;
            m_particleMeshes[i]->Draw(device, *material);
            material->vertexColors = vertexColors;
        }
        device.state.depth = Render::Depth::ReadWrite;
    }
}
