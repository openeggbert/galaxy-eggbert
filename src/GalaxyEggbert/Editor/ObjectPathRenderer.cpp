#include "ObjectPathRenderer.hpp"
#include <GalaxyEggbert/Game/ScaledTexture.hpp>
#include <GalaxyEggbert/Game/DirectionalCubeTiles.hpp>
#include <GalaxyEggbert/Game/TexturedMesh.hpp>
#include <GalaxyEggbert/Game/TileAtlas.hpp>
#include <GalaxyEggbert/Game/WorldRuntime.hpp>
#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Render/Camera.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/MeshData.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

namespace GalaxyEggbert::Editor
{
void ObjectPathRenderer::Draw(Render::Device &device,
                                const Render::Camera &camera, const Worlds::World &world)
{
    using Math::Mat4;
    using Render::Blend;
    using Render::Depth;
    auto markers = BuildObjectPathMarkers(CollectMoveObjects(world));
    if (markers.empty())
    {
        markers_.clear();
        mesh_.reset();
        return;
    }
    if (texture_.Empty())
    {
        Game::LoadScaledTexture(texture_, "Content/icons/object-m.png");
        material_.texture = &texture_;
        material_.leastAlpha = 80;
    }
    if (!mesh_ || markers != markers_)
    {
        markers_ = std::move(markers);
        auto mesh = Game::MakeTexturedMeshBuilder();
        const Game::TileAtlas atlas;
        for (const auto &marker : markers_)
        {
            Render::BoxFaces faces;
            Game::ConfigureDirectionalCubeFaces(marker.icon, atlas.GetTileUv(marker.icon),
                                                atlas.GetTileUv(107), faces);
            Game::AddDoubleSidedCenteredBox(mesh,
                                            {marker.x - Game::WorldRuntime::kWorldCenterX, marker.y,
                                             marker.z - Game::WorldRuntime::kWorldCenterZ},
                                            faces);
        }
        mesh_ = Game::UploadTexturedMesh(mesh.Mesh());
    }
    material_.world = Mat4::Identity();
    material_.view = camera.View();
    material_.projection = camera.Projection();
    // Depth writes hide the rear paint behind opaque foreground paint, while alpha-test
    // holes show the rear edges. Every face is double-sided, including from inside.
    device.state.blend = Blend::Opaque;
    device.state.depth = Depth::ReadWrite;
    mesh_->Draw(device, material_);
    device.state.depth = Depth::Off; // subsequent editor controls are screen overlays
}
} // namespace GalaxyEggbert::Editor
