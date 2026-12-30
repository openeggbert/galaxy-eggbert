#pragma once
#include "ObjectPathMarkers.hpp"
#include <GalaxyEggbert/Render/Camera.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/Mesh.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>
#include <memory>

namespace GalaxyEggbert::Editor
{
class ObjectPathRenderer
{
  public:
    void Draw(Render::Device &device,
              const Render::Camera &camera, const Worlds::World &world);

  private:
    std::vector<ObjectPathMarker> markers_;
    Render::Texture texture_;
    Render::Material material_;
    std::unique_ptr<Render::Mesh> mesh_;
};
} // namespace GalaxyEggbert::Editor
