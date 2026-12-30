#include <GalaxyEggbert/Game/WorldRenderer.hpp>

#include <GalaxyEggbert/Game/ModelSubdivision.hpp>

#include <GalaxyEggbert/Game/BlockModels.hpp>
#include <GalaxyEggbert/Game/TerrainRenderer.hpp>
#include <GalaxyEggbert/Game/TexturedMesh.hpp>

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Frustum.hpp>
#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Image.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/Mesh.hpp>
#include <GalaxyEggbert/Render/MeshData.hpp>
#include <GalaxyEggbert/Render/Paint.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>
#include <GalaxyEggbert/Render/VertexLayout.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <iterator>
#include <span>

namespace GalaxyEggbert::Game
{
    namespace
    {
        using Math::Mat4;
        using Math::Vec2;
        using Math::Vec3;

        void SetCamera(Render::Material& material, const SceneCamera& camera)
        {
            material.view = camera.view;
            material.projection = camera.projection;
            material.world = Mat4::Identity();
        }

        bool PartShown(const SceneModel& model, const Assets::ModelPart& part)
        {
            if (model.sawSeconds >= 0.0f && !IsVisibleSawPart(part.name, model.sawSeconds))
            {
                return false;
            }
            // A teleporter's other sides: its plate and lights only.
            return !(model.boothFrontOnly && IsBoothBodyPart(part.name));
        }

        // The decals are fogged as the rest of the world (the effects layer).
        void FogDecals(Render::Material& material, const SceneFrame& frame)
        {
            material.fog.on = frame.effects.enabled;
            if (frame.effects.enabled)
            {
                material.fog.color = frame.effects.fogColor;
                material.fog.start = frame.effects.fogStart;
                material.fog.end = frame.effects.fogEnd;
            }
        }

        // The glows a batch's quads shine at (SceneQuad::glow), each once, in order.
        std::vector<float> DistinctGlows(const std::vector<SceneQuad>& quads)
        {
            std::vector<float> glows;
            for (const auto& quad : quads)
            {
                if (std::find(glows.begin(), glows.end(), quad.glow) == glows.end())
                {
                    glows.push_back(quad.glow);
                }
            }
            std::sort(glows.begin(), glows.end());
            return glows;
        }

        // Ultra's billboards: each quad's light from around (SceneQuad::gi) in its vertex colour, halved.
        std::unique_ptr<Render::Mesh> GiQuadMesh(const std::vector<SceneQuad>& quads)
        {
            Render::MeshBuilder mesh({.colors = true});
            for (const auto& quad : quads)
            {
                const auto half = [](float v) { return std::clamp(v * 0.5f, 0.0f, 1.0f); };
                mesh.SetColor(Math::Color::FromUnit(half(quad.gi.x), half(quad.gi.y), half(quad.gi.z), 1.0f));
                mesh.AddBillboard(quad.center, quad.size, quad.right, quad.up, quad.uv);
            }
            if (mesh.Mesh().Empty())
            {
                return nullptr;
            }
            return std::make_unique<Render::Mesh>(mesh.Mesh(), Render::VertexLayout::PositionColorTexture);
        }

        // The mean of quads' light from around.
        Vec3 MeanGi(const std::vector<SceneQuad>& quads)
        {
            Vec3 sum(0.0f, 0.0f, 0.0f);
            for (const auto& quad : quads) sum = sum + quad.gi;
            return quads.empty() ? Vec3(1.0f, 1.0f, 1.0f) : sum / static_cast<float>(quads.size());
        }

        Render::MeshBuilder QuadMesh(const std::vector<SceneQuad>& quads)
        {
            auto mesh = MakeTexturedMeshBuilder();
            for (const auto& quad : quads)
            {
                mesh.AddBillboard(quad.center, quad.size, quad.right, quad.up, quad.uv);
            }
            return mesh;
        }
    }

    void WorldRenderer::Draw(Render::Device& device, const SceneFrame& frame,
                             const WorldRenderAssets& assets, const TerrainDrawnHook& terrainDrawn)
    {
        if (!frame.world)
        {
            return;
        }
        ApplyFog(device, frame, assets);
        DrawBackground(device, frame, assets);
        if (frame.terrain && assets.terrainRenderer != nullptr && assets.terrain != nullptr)
        {
            DrawTerrainPass(device, frame, assets, terrainDrawn);
        }
        // Real alpha transparency for every billboard (the pictures' alpha is straight).
        device.state.blend = Render::Blend::Alpha;
        DrawBillboards(device, frame, assets);
        if (frame.effects.enabled)
        {
            DrawParticles(device, frame, assets);
        }
    }

    void WorldRenderer::DrawAids(Render::Device& device, const SceneFrame& frame,
                                 const WorldRenderAssets& assets)
    {
        if (frame.aidBoxes.empty() && frame.aidLines.empty() && frame.xrayMarkers.empty()) return;
        const auto inv = Math::Inverse(frame.camera.view);
        const auto right = inv.Right(), up = inv.Up();
        const auto forward = inv.Forward();
        const float pixelSize = 2.0f * std::tan(frame.camera.fieldOfView*.5f) /
                                static_cast<float>(device.Height());
        m_aidLines.Clear();
        for (const auto& box : frame.aidBoxes) m_aidLines.AddBox(box.center,box.size,box.color);
        for (const auto& line : frame.aidLines) m_aidLines.Add(line.from,line.to,line.color);
        const Render::DrawState saved = device.state;
        device.state.depth = Render::Depth::Off;
        device.state.blend = Render::Blend::Alpha;
        device.state.cull = Render::Cull::None;
        Render::Material material;
        SetCamera(material,frame.camera);
        // One mesh per sheet, usual icons with a coloured diamond, at least 24 pixels.
        for (auto sheet : {SceneSheet::Element,SceneSheet::ObjectM})
        {
            auto mesh = MakeTexturedMeshBuilder();
            for (const auto& marker : frame.xrayMarkers)
            {
                if (marker.sheet != sheet) continue;
                const float depth = Math::Dot(marker.center-frame.camera.position,forward);
                if (depth <= .05f) continue;
                const float size = std::max(.65f,24.0f*pixelSize*depth);
                mesh.AddBillboard(marker.center,Vec2(size,size),right,up,marker.uv);
                const auto r = right*(size*.75f), u = up*(size*.75f);
                m_aidLines.Add(marker.center+r,marker.center+u,marker.color);
                m_aidLines.Add(marker.center+u,marker.center-r,marker.color);
                m_aidLines.Add(marker.center-r,marker.center-u,marker.color);
                m_aidLines.Add(marker.center-u,marker.center+r,marker.color);
            }
            const auto* source = SheetMaterial(sheet,assets);
            if (!mesh.Mesh().Empty() && source)
            {
                material.texture = source->texture;
                UploadTexturedMesh(mesh.Mesh())->Draw(device,material);
            }
        }
        m_aidLines.Draw(device,frame.camera.view,frame.camera.projection,true);
        device.state = saved;
    }

    void WorldRenderer::DrawBackground(Render::Device& device, const SceneFrame& frame,
                                       const WorldRenderAssets& assets)
    {
        // One huge camera-facing quad far behind the scene, its edges outside the view at
        // kBackgroundDistance whatever the window's aspect (kBackgroundMargin covers the diagonal).
        if (assets.background == nullptr)
        {
            return;
        }
        const auto& camera = frame.camera;
        const auto invView = Math::Inverse(camera.view);
        const auto cameraRight = invView.Right();
        const auto cameraUp = invView.Up();

        constexpr float kBackgroundDistance = 900.0f; // < the camera's 1000 far plane
        constexpr float kBackgroundMargin = 1.3f;
        const float halfHeight = kBackgroundDistance * std::tan(camera.fieldOfView * 0.5f) * kBackgroundMargin;
        const float halfWidth = halfHeight * camera.aspectRatio;

        const auto& camPos = camera.position;
        const auto& camTarget = camera.target;
        Vec3 forward(camTarget.x - camPos.x, camTarget.y - camPos.y, camTarget.z - camPos.z);
        forward = Math::Normalize(forward);
        const Vec3 quadCenter(camPos.x + forward.x * kBackgroundDistance, camPos.y + forward.y * kBackgroundDistance,
                                 camPos.z + forward.z * kBackgroundDistance);

        // A distant panorama (owner 2026-11-02, OR-0053). The original tiles its 640 x 480 picture
        // and scrolls it at 2/3 of the world's scroll (Decor.cpp:650-700); here the picture is
        // wrapped round the horizon N times, N the whole number of screen widths in a turn, turning
        // the camera scrolls it, and the camera's height moves it up and down at 2/3.
        constexpr float kTwoPi = 6.28318530718f;
        const float verticalFov = camera.fieldOfView;
        const float horizontalFov = 2.0f * std::atan(std::tan(verticalFov * 0.5f) * camera.aspectRatio);
        const float repeats = std::max(1.0f, std::round(kTwoPi / horizontalFov));
        const float imageAngleWide = kTwoPi / repeats;      // one picture's width, radians
        const float imageAngleHigh = imageAngleWide * 0.75f; // 640 x 480
        const float quadAngleWide = 2.0f * std::atan(halfWidth / kBackgroundDistance);
        const float quadAngleHigh = 2.0f * std::atan(halfHeight / kBackgroundDistance);
        const float yaw = std::atan2(forward.x, -forward.z);
        const float pitch = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
        const float uWidth = quadAngleWide / imageAngleWide;
        const float vHeight = quadAngleHigh / imageAngleHigh;
        const float uCenter = yaw / imageAngleWide;
        constexpr float kParallax = 2.0f / 3.0f;
        const float vCenter = 0.5f - (camPos.y * 64.0f * kParallax) / 480.0f - pitch / imageAngleHigh;
        auto mesh = MakeTexturedMeshBuilder();
        mesh.AddBillboard(quadCenter, Vec2(halfWidth * 2.0f, halfHeight * 2.0f), cameraRight, cameraUp,
                          Render::UvRect{uCenter - uWidth * 0.5f, vCenter - vHeight * 0.5f,
                                                      uCenter + uWidth * 0.5f, vCenter + vHeight * 0.5f});
        if (!mesh.Mesh().Empty())
        {
            m_backgroundMesh = UploadTexturedMesh(mesh.Mesh());
            SetCamera(*assets.background, camera);
            // The panorama wraps (its UVs run past 0..1).
            device.state.samplers[0] = Render::Sampler::LinearWrap;
            m_backgroundMesh->Draw(device, *assets.background);
        }
    }

    void WorldRenderer::DrawTerrainPass(Render::Device& device, const SceneFrame& frame,
                                        const WorldRenderAssets& assets, const TerrainDrawnHook& terrainDrawn)
    {
        auto& terrain = *assets.terrainRenderer;
        SetCamera(*assets.terrain, frame.camera);
        // The 3D effects' shaders, where the device compiles them: water and lava, and the terrain's
        // shadowed, occluded, point-lit shading (SceneShaders.hpp).
        TerrainShading shading;
        if (frame.effects.surfaces && m_surfaces.Prepare())
        {
            m_surfaces.Update(device, *assets.terrain, frame, frame.effects.ultra ? assets.ultra : nullptr);
            shading.lava = m_surfaces.Lava();
            shading.water = m_surfaces.Water();
        }
        // Medium: the terrain's occlusion (its shaders, no shadow, no lights); high: the shadow map and
        // the lights on the terrain, the cubes, the grass and the models too.
        m_sceneShading = (frame.effects.occlusion || frame.effects.shadowMap || frame.effects.pointLights) &&
                         m_scene.Prepare();
        m_modelShading = m_sceneShading && (frame.effects.shadowMap || frame.effects.pointLights);
        if (m_sceneShading)
        {
            m_scene.SetFrame(device, frame, *assets.terrain, frame.effects.ultra ? assets.ultra : nullptr);
            shading.occluded = m_scene.Occluded();
            shading.lit = m_scene.Lit();
            // GALAXY_RELIEF_GI=0: the reliefs without it (the open sky's light everywhere), to compare.
            static const bool reliefGiOff = [] { const char* v = std::getenv("GALAXY_RELIEF_GI"); return v && *v == '0'; }();
            if (m_scene.UltraActive() && !reliefGiOff)
            {
                shading.reliefGi = [this, &device](const Render::Texture* table, const Vec3& boxMin)
                { m_scene.SetReliefGi(device, table, boxMin); };
            }
            shading.cutout = m_scene.Cutout();
        }
        // The reliefs near the camera's target (Q-012), then the opaque terrain; its semi-transparent
        // pass (water) after the models.
        {
            const auto reliefStart = std::chrono::steady_clock::now();
            const int shownBefore = terrain.ReliefChunksShown();
            terrain.UpdateRelief(frame.reliefTarget, frame.reliefRadius, frame.reliefBudget);
            if (frame.reportReliefTiming)
            {
                const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - reliefStart);
                std::cout << "GalaxyEggbert: relief: " << terrain.ReliefChunksShown() - shownBefore
                          << " chunk(s), " << terrain.ReliefTriangleCount() << " triangles built in "
                          << ms.count() << " ms." << std::endl;
            }
        }
        terrain.DrawOpaque(device, *assets.terrain, &shading);
        if (frame.effects.enabled)
        {
            DrawShadows(device, frame);
        }

        DrawCubes(device, frame, assets);

        if (assets.grass != nullptr)
        {
            // Icon 107's grass-top overlay: its own texture and material, right after the opaque terrain.
            SetCamera(*assets.grass, frame.camera);
            if (m_modelShading)
            {
                terrain.DrawGrass(device, m_scene.LitWith(device, assets.grass->texture, Mat4::Identity()));
            }
            else
            {
                terrain.DrawGrass(device, *assets.grass);
            }
        }

        if (assets.models != nullptr)
        {
            for (std::size_t i = 0; i < frame.opaqueModels.size(); ++i)
            {
                if (static_cast<int>(i) == frame.vehiclePassStart)
                {
                    device.state.cull = Render::Cull::BackFaces;
                }
                DrawModel(device, frame, *assets.models, frame.opaqueModels[i]);
            }
            if (frame.vehiclePassStart == static_cast<int>(frame.opaqueModels.size()))
            {
                device.state.cull = Render::Cull::BackFaces;
            }
            for (const auto& model : frame.objectModels)
            {
                DrawModel(device, frame, *assets.models, model);
            }
            if (frame.objectModelPass)
            {
                device.state.cull = Render::Cull::BackFaces;
            }
        }

        DrawDecals(device, frame, assets);

        if (assets.models != nullptr)
        {
            // Blended over the completed opaque scene: depth read, so walls in front hide it while
            // what lies behind shows through.
            for (const auto& model : frame.translucentModels)
            {
                DrawModel(device, frame, *assets.models, model);
            }
            for (const auto& model : frame.editorStarts)
            {
                DrawModel(device, frame, *assets.models, model);
            }
        }

        // The terrain's semi-transparent pass after Blupi and every model, so water covers what lies
        // in it (OR-0052: a chest under water looked dry from above).
        device.state.cull = Render::Cull::BackFaces;
        if (shading.water != nullptr)
        {
            m_surfaces.BindTextures(device, *assets.terrain, frame.effects.ultra ? assets.ultra : nullptr);
        }
        terrain.DrawTransparent(device, *assets.terrain, &shading);

        if (terrainDrawn)
        {
            terrainDrawn(device);
        }
    }

    void WorldRenderer::DrawCubes(Render::Device& device, const SceneFrame& frame,
                                  const WorldRenderAssets& assets)
    {
        // The lift and crate objects: lit textured cubes on the terrain's sheet, rebuilt every frame
        // (their icons animate); then the crates blown away, each its cube in its own transform.
        if (assets.cubes == nullptr)
        {
            return;
        }
        auto cubeMesh = MakeLitTexturedMeshBuilder();
        for (const auto& cube : frame.cubes)
        {
            AddCenteredBox(cubeMesh, cube.center, cube.size, cube.faces);
        }
        // With the effects' shading the cubes take the terrain's light, shadows and point lights.
        const auto cubeEffect = [&](const Mat4& world) -> Render::Paint& {
            if (m_modelShading)
            {
                return m_scene.LitWith(device, assets.cubes->texture, world);
            }
            SetCamera(*assets.cubes, frame.camera);
            assets.cubes->world = world;
            return *assets.cubes;
        };
        if (!cubeMesh.Mesh().Empty())
        {
            m_cubeMesh = UploadLitTexturedMesh(cubeMesh.Mesh());
            m_cubeMesh->Draw(device, cubeEffect(Mat4::Identity()));
        }
        for (const auto& piece : frame.cubePieces)
        {
            auto pieceMesh = MakeLitTexturedMeshBuilder();
            AddCenteredBox(pieceMesh, Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f, 1.0f, 1.0f), piece.uv);
            auto pieceRenderer = UploadLitTexturedMesh(pieceMesh.Mesh());
            pieceRenderer->Draw(device, cubeEffect(piece.world));
            assets.cubes->world = Mat4::Identity();
        }
    }

    void WorldRenderer::DrawModel(Render::Device& device, const SceneFrame& frame,
                                  Render::Material& material, const SceneModel& model)
    {
        if (model.model == nullptr)
        {
            return;
        }
        if (model.cullRadius >= 0.0f)
        {
            // Out of view: not drawn (its sphere widened by the caller for depth scale and offset).
            const Math::Frustum viewFrustum(frame.camera.view * frame.camera.projection);
            if (!viewFrustum.MayShow(model.cullCenter, model.cullRadius))
            {
                ++m_statistics.modelsCulled;
                return;
            }
        }
        model.model->Pose(model.clip, model.seconds, model.loop, m_bones);
        // Mirroring turns the triangles' winding round.
        device.state.cull = model.cull == SceneCull::Clockwise
                                              ? Render::Cull::FrontFaces
                                              : Render::Cull::BackFaces;
        // With the effects' shading: the model shader (shadow, point lights), lit as `material` is set up.
        const bool shaded = m_modelShading && m_scene.PrepareModel(material, m_bones, model.world, model.alpha,
                                                                   model.tinted, model.tint);
        if (shaded)
        {
            if (model.translucent)
            {
                device.state.blend = Render::Blend::Premultiplied;
                device.state.depth = Render::Depth::ReadOnly;
            }
            auto& shader = m_scene.Model();
            const auto& parts = model.model->Parts();
            for (std::size_t i = 0; i < parts.size(); ++i)
            {
                const auto& part = parts[i];
                if (!PartShown(model, part))
                {
                    continue;
                }
                const Render::Texture* texture = i < model.partTextures.size() && model.partTextures[i] != nullptr
                                                   ? model.partTextures[i]
                                                   : part.texture.get();
                if (texture != nullptr)
                {
                    shader.SetTexture(device, 0, *texture);
                }
                m_scene.SetPartMaterial(model.partMaterials != nullptr && i < model.partMaterials->size()
                                            ? &(*model.partMaterials)[i]
                                            : nullptr);
                DrawModelPart(device, shader, part, m_scene.UltraActive());
                if (model.counted)
                {
                    m_statistics.modelTriangles += static_cast<long long>(part.mesh->TriangleCount());
                }
            }
            if (model.translucent)
            {
                device.state.blend = Render::Blend::Opaque;
                device.state.depth = Render::Depth::ReadWrite;
            }
            if (model.editorSelected)
            {
                // The selection overlay stays the standard Material's: it takes this pose. Its skinning rounds
                // a little otherwise than the model shader's, so its red lay just behind the very mesh it
                // marks and the depth test hid it: pulled toward the camera a hair.
                material.world = model.world;
                material.view = frame.camera.view;
                material.projection = frame.camera.projection;
                material.bones = m_bones;
                device.state.depthBias = {.constant = -0.00002f, .slope = -1.0f};
                DrawSelectionOverlay(device, material, model);
                device.state.depthBias = {};
            }
            if (model.counted)
            {
                ++m_statistics.modelDraws;
            }
            return;
        }
        material.world = model.world;
        material.view = frame.camera.view;
        material.projection = frame.camera.projection;
        material.bones = m_bones;
        if (model.translucent)
        {
            device.state.blend = Render::Blend::Premultiplied;
            device.state.depth = Render::Depth::ReadOnly;
        }
        material.alpha = model.alpha;
        if (model.tinted)
        {
            material.diffuse = model.tint;
            material.specular = Vec3();
        }
        const auto& parts = model.model->Parts();
        for (std::size_t i = 0; i < parts.size(); ++i)
        {
            const auto& part = parts[i];
            if (!PartShown(model, part))
            {
                continue;
            }
            const Render::Texture* texture = i < model.partTextures.size() && model.partTextures[i] != nullptr
                                                   ? model.partTextures[i]
                                                   : part.texture.get();
            material.texture = texture;
            part.mesh->Draw(device, material);
            if (model.counted)
            {
                m_statistics.modelTriangles += static_cast<long long>(part.mesh->TriangleCount());
            }
        }
        if (model.tinted)
        {
            material.diffuse = Vec3(1.0f);
            material.specular = Vec3(1.0f);
        }
        material.alpha = 1.0f;
        if (model.translucent)
        {
            device.state.blend = Render::Blend::Opaque;
            device.state.depth = Render::Depth::ReadWrite;
        }
        if (model.editorSelected)
        {
            DrawSelectionOverlay(device, material, model);
        }
        if (model.counted)
        {
            ++m_statistics.modelDraws;
        }
    }

    void WorldRenderer::DrawModelPart(Render::Device& device, Render::Paint& paint, const Assets::ModelPart& part,
                                      bool smoother)
    {
        const Render::Mesh* smooth = smoother ? SmoothPart(part) : nullptr;
        (smooth != nullptr ? *smooth : *part.mesh).Draw(device, paint);
    }

    const Render::Mesh* WorldRenderer::SmoothPart(const Assets::ModelPart& part)
    {
        const auto known = m_smoothParts.find(&part);
        if (known != m_smoothParts.end())
        {
            return known->second.get();
        }
        std::unique_ptr<const Render::Mesh> smooth; // stays empty where the part cannot be made smoother
        constexpr std::size_t kMostTriangles = 60000;
        if (part.mesh->TriangleCount() <= kMostTriangles)
        {
            try
            {
                const auto source = Assets::ReadPartGeometry(part);
                constexpr SubdivisionLayout kLayout{
                    .stride = sizeof(Assets::SkinnedVertex),
                    .position = offsetof(Assets::SkinnedVertex, position),
                    .normal = offsetof(Assets::SkinnedVertex, normal),
                    .uv = offsetof(Assets::SkinnedVertex, texCoord),
                    .weights = offsetof(Assets::SkinnedVertex, boneWeights),
                    .bones = offsetof(Assets::SkinnedVertex, boneIndices),
                };
                // Three cuts an edge where the part is small, two where it is already fine.
                const int cuts = part.mesh->TriangleCount() <= 4000 ? 3 : 2;
                const auto mesh =
                    SubdivideMesh(reinterpret_cast<const std::uint8_t*>(source.vertices.data()),
                                  static_cast<int>(source.vertices.size()),
                                  std::vector<std::uint32_t>(source.indices.begin(), source.indices.end()), kLayout, cuts);
                if (!mesh.indices.empty())
                {
                    smooth = std::make_unique<const Render::Mesh>(std::as_bytes(std::span(mesh.vertices)),
                                                                  Render::VertexLayout::Skinned, mesh.indices);
                }
            }
            catch (const std::exception& error)
            {
                std::cout << "GalaxyEggbert: Ultra: a model part not made smoother (" << error.what() << ")." << std::endl;
            }
        }
        return m_smoothParts.emplace(&part, std::move(smooth)).first->second.get();
    }

    void WorldRenderer::DrawSelectionOverlay(Render::Device& device, Render::Material& material,
                                             const SceneModel& model)
    {
        // The editor's selection: the exact posed mesh again, in depth-tested translucent red.
        if (m_whiteTexture.Empty())
        {
            m_whiteTexture = Render::Texture(Render::Image(1, 1, Math::Colors::White));
        }
        const auto diffuse = material.diffuse;
        const auto alpha = material.alpha;
        const auto emission = material.emissive;
        material.emissive = {1.0f, 0.0f, 0.0f};
        material.diffuse = {0.0f, 0.0f, 0.0f};
        material.alpha = 0.35f;
        material.texture = &m_whiteTexture;
        device.state.blend = Render::Blend::Alpha;
        device.state.depth = Render::Depth::ReadOnly;
        for (const auto& part : model.model->Parts())
        {
            if (!PartShown(model, part))
            {
                continue;
            }
            DrawModelPart(device, material, part, m_scene.UltraActive()); // Ultra: over the same smoother mesh, not inside it
        }
        material.diffuse = diffuse;
        material.alpha = alpha;
        material.emissive = emission;
        device.state.blend = Render::Blend::Opaque;
        device.state.depth = Render::Depth::ReadWrite;
    }

    void WorldRenderer::DrawDecals(Render::Device& device, const SceneFrame& frame,
                                   const WorldRenderAssets& assets)
    {
        // The signs' painted faces (MR-0006), each face only from its own side: drawn from both, the
        // plate on the far side of a thin numbered post showed mirrored beside it.
        if (frame.signDecalPass)
        {
            auto& material = m_decalMaterial;
            FogDecals(material, frame);
            SetCamera(material, frame.camera);
            device.state.blend = Render::Blend::Premultiplied;
            device.state.cull = Render::Cull::BackFaces;
            for (const auto& decal : frame.signDecals)
            {
                const auto mesh = QuadMesh(decal.quads);
                if (auto renderer = UploadTexturedMesh(mesh.Mesh()))
                {
                    material.texture = decal.texture;
                    renderer->Draw(device, material);
                }
            }
            device.state.cull = Render::Cull::BackFaces;
            device.state.blend = Render::Blend::Opaque;
        }

        // The glue death's strands, in the glue model's plane.
        if (frame.glueStrands.shown && assets.element != nullptr && !frame.glueStrands.mesh.Empty())
        {
            if (auto renderer = UploadTexturedMesh(frame.glueStrands.mesh))
            {
                SetCamera(*assets.element, frame.camera);
                renderer->Draw(device, *assets.element);
            }
        }

        // Painted sparks facing the camera over their models (Q-005).
        if (!frame.electrodeSparks.empty() || !frame.dynamiteSparks.empty())
        {
            auto& material = m_decalMaterial;
            FogDecals(material, frame);
            SetCamera(material, frame.camera);
            device.state.blend = Render::Blend::Premultiplied;
            device.state.cull = Render::Cull::None;
            for (const auto* sparks : {&frame.electrodeSparks, &frame.dynamiteSparks})
            {
                for (const auto& spark : *sparks)
                {
                    const auto mesh = QuadMesh(spark.quads);
                    if (auto renderer = UploadTexturedMesh(mesh.Mesh()))
                    {
                        material.texture = spark.texture;
                        renderer->Draw(device, material);
                    }
                }
            }
            device.state.cull = Render::Cull::BackFaces;
            device.state.blend = Render::Blend::Opaque;
        }
    }

    Render::Material* WorldRenderer::SheetMaterial(SceneSheet sheet, const WorldRenderAssets& assets) const
    {
        switch (sheet)
        {
            case SceneSheet::Element: return assets.element;
            case SceneSheet::ObjectM: return assets.objectM;
            case SceneSheet::Explo: return assets.explo;
            case SceneSheet::Blupi: return assets.blupi;
            case SceneSheet::Blupi1: return assets.blupi1;
            case SceneSheet::BigDecor: return assets.bigDecor;
        }
        return nullptr;
    }

    void WorldRenderer::DrawBillboards(Render::Device& device, const SceneFrame& frame,
                                       const WorldRenderAssets& assets)
    {
        // Rebuilt every frame: a billboard's corners follow the camera's right and up.
        const bool shadowedSprites = m_modelShading && m_scene.ShadowMapped();
        m_glowMeshes.clear();
        if (m_billboardMeshes.size() < frame.billboards.size())
        {
            m_billboardMeshes.resize(frame.billboards.size());
        }
        for (std::size_t i = 0; i < frame.billboards.size(); ++i)
        {
            const auto& batch = frame.billboards[i];
            auto* material = SheetMaterial(batch.sheet, assets);
            if (material == nullptr || batch.quads.empty())
            {
                continue;
            }
            if (shadowedSprites && m_scene.UltraActive())
            {
                // Ultra: lit as the rest, what shines apart above white (SceneShaders::SpriteWith).
                for (const float glow : DistinctGlows(batch.quads))
                {
                    std::vector<SceneQuad> shining;
                    std::copy_if(batch.quads.begin(), batch.quads.end(), std::back_inserter(shining),
                                 [glow](const SceneQuad& quad) { return quad.glow == glow; });
                    auto part = GiQuadMesh(shining);
                    auto* program = m_scene.UltraParticleWith(device, material->texture, glow, Vec3(1.0f, 1.0f, 1.0f),
                                                              /*colorIsGi=*/true, batch.alpha);
                    if (!part || program == nullptr)
                    {
                        continue;
                    }
                    m_glowMeshes.push_back(std::move(part));
                    m_glowMeshes.back()->Draw(device, *program);
                }
                continue;
            }
            const auto mesh = QuadMesh(batch.quads);
            if (mesh.Mesh().Empty())
            {
                continue;
            }
            m_billboardMeshes[i] = UploadTexturedMesh(mesh.Mesh());
            if (shadowedSprites)
            {
                // High: the sprite darkened where the sun's shadow falls on it.
                m_billboardMeshes[i]->Draw(device, m_scene.SpriteWith(device, material->texture, batch.alpha));
                continue;
            }
            SetCamera(*material, frame.camera);
            if (batch.alpha != 1.0f)
            {
                material->alpha = batch.alpha;
            }
            m_billboardMeshes[i]->Draw(device, *material);
            if (batch.alpha != 1.0f)
            {
                material->alpha = 1.0f;
            }
        }
        // The big decor's marine cells: the object channel's animation, on object-m.png.
        if (assets.objectM != nullptr && !frame.marine.empty())
        {
            const auto mesh = QuadMesh(frame.marine);
            if (!mesh.Mesh().Empty())
            {
                m_marineMesh = UploadTexturedMesh(mesh.Mesh());
                if (shadowedSprites)
                {
                    m_marineMesh->Draw(device, m_scene.SpriteWith(device, assets.objectM->texture, 1.0f, 1.0f,
                                                                  MeanGi(frame.marine)));
                    return;
                }
                SetCamera(*assets.objectM, frame.camera);
                m_marineMesh->Draw(device, *assets.objectM);
            }
        }
    }
}
