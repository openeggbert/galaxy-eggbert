#pragma once

#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Quaternion.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <ratio>
#include <span>
#include <string>
#include <vector>

namespace GalaxyEggbert::Render
{
    class Mesh;
    class Texture;
}

namespace GalaxyEggbert::Assets
{
    // The models in avatars3d/ (written by tools/rd4_to_gltf): triangles that hang on bones, and clips
    // that move the bones. One folder a model, described by its avatar.skinnedmodel.json.

    // Times inside a clip, in whole 0.1 microseconds: the same picture on every computer.
    using ClipTime = std::chrono::duration<std::int64_t, std::ratio<1, 10'000'000>>;
    [[nodiscard]] ClipTime ToClipTime(double seconds);

    // As in the .verts.bin files: 52 bytes, Render::VertexLayout::Skinned.
    struct SkinnedVertex
    {
        Math::Vec3 position;
        Math::Vec3 normal;
        Math::Vec2 texCoord;
        std::array<float, 4> boneWeights{};
        std::array<std::uint8_t, 4> boneIndices{};
    };
    static_assert(sizeof(SkinnedVertex) == 52);

    struct Skeleton
    {
        std::vector<int> parents; // of each bone: an earlier one, or -1
        std::vector<Math::Mat4> bindPose; // each bone as it was modelled, from its parent
        std::vector<Math::Mat4> inverseBindPose; // from the model to the bone as it was modelled
    };

    struct Keyframe
    {
        ClipTime time{};
        Math::Vec3 translation;
        Math::Quat rotation;
        Math::Vec3 scale{1.0f, 1.0f, 1.0f};
    };

    struct BoneTrack
    {
        int bone = 0;
        std::vector<Keyframe> keys; // by time, at least one
    };

    struct AnimationClip
    {
        ClipTime length{};
        std::vector<BoneTrack> tracks; // the bones without one keep the bind pose
    };

    // A part's triangles, in memory.
    struct PartGeometry
    {
        std::vector<SkinnedVertex> vertices;
        std::vector<std::uint16_t> indices;
    };

    struct ModelPart
    {
        std::string name;
        Math::Vec4 color{1.0f, 1.0f, 1.0f, 1.0f}; // multiplies the texture
        std::string verticesFile; // for ReadPartGeometry()
        std::string indicesFile;
        std::string textureFile; // empty: no texture

        // On the graphics card, once SkinnedModel::Upload() was called.
        std::shared_ptr<const Render::Mesh> mesh;
        std::shared_ptr<const Render::Texture> texture; // nullptr: none
    };

    class SkinnedModel
    {
    public:
        // Reads the description, the skeleton and the clips. Throws std::runtime_error naming the file.
        explicit SkinnedModel(const std::string& descriptionPath);

        // Reads the parts' triangles and textures and puts them on the graphics card.
        void Upload();

        [[nodiscard]] const std::vector<ModelPart>& Parts() const noexcept { return parts_; }
        [[nodiscard]] const std::map<std::string, AnimationClip>& Clips() const noexcept { return clips_; }
        [[nodiscard]] std::size_t BoneCount() const noexcept { return skeleton_.parents.size(); }

        // Where the bones have taken the model `seconds` after the clip's beginning: one matrix a bone, for
        // the shader. After its end a clip starts again (`loop`) or stands at its last picture. The clip
        // must exist (std::out_of_range).
        void Pose(const std::string& clip, double seconds, bool loop, std::vector<Math::Mat4>& bones) const;

    private:
        Skeleton skeleton_;
        std::vector<ModelPart> parts_;
        std::map<std::string, AnimationClip> clips_;
    };

    [[nodiscard]] PartGeometry ReadPartGeometry(const ModelPart& part);
}
