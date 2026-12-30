#include <GalaxyEggbert/Assets/SkinnedModel.hpp>

#include <GalaxyEggbert/Assets/Json.hpp>
#include <GalaxyEggbert/Render/Image.hpp>
#include <GalaxyEggbert/Render/Mesh.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <type_traits>

namespace GalaxyEggbert::Assets
{
    // The files hold numbers as every computer the game runs on keeps them in memory.
    static_assert(std::endian::native == std::endian::little);

    namespace
    {
        std::string ReadFile(const std::string& path)
        {
            std::ifstream file(path, std::ios::binary);
            std::string bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
            if (!file)
            {
                throw std::runtime_error(path + ": cannot be read");
            }
            return bytes;
        }

        // Takes one value after another from a binary file.
        class BinaryReader
        {
        public:
            explicit BinaryReader(const std::string& path) : path_(path), bytes_(ReadFile(path)) {}

            template <class T>
            [[nodiscard]] T Read()
            {
                static_assert(std::is_trivially_copyable_v<T>);
                T value;
                if (bytes_.size() - at_ < sizeof(T))
                {
                    Fail("ends too early");
                }
                std::memcpy(&value, bytes_.data() + at_, sizeof(T));
                at_ += sizeof(T);
                return value;
            }

            // A number of things that follow, each of at least `size` bytes.
            [[nodiscard]] int ReadCount(std::size_t size)
            {
                const auto count = Read<std::int32_t>();
                if (count < 0 || static_cast<std::size_t>(count) > (bytes_.size() - at_) / size)
                {
                    Fail("says it holds more than it does");
                }
                return count;
            }

            [[noreturn]] void Fail(const char* what) const { throw std::runtime_error(path_ + ": " + what); }

        private:
            std::string path_;
            std::string bytes_;
            std::size_t at_ = 0;
        };

        // The whole file as an array of T.
        template <class T>
        std::vector<T> ReadArray(const std::string& path)
        {
            static_assert(std::is_trivially_copyable_v<T>);
            const std::string bytes = ReadFile(path);
            if (bytes.size() % sizeof(T) != 0)
            {
                throw std::runtime_error(path + ": cut off");
            }
            std::vector<T> values(bytes.size() / sizeof(T));
            std::memcpy(values.data(), bytes.data(), bytes.size());
            return values;
        }

        Skeleton ReadSkeleton(const std::string& path)
        {
            BinaryReader in(path);
            Skeleton skeleton;
            const int bones = in.ReadCount(sizeof(std::int32_t) + 2 * sizeof(Math::Mat4));
            for (int i = 0; i < bones; ++i)
            {
                skeleton.parents.push_back(in.Read<std::int32_t>());
                if (skeleton.parents.back() >= i)
                {
                    in.Fail("a bone comes before its parent");
                }
            }
            for (int i = 0; i < bones; ++i)
            {
                skeleton.bindPose.push_back(in.Read<Math::Mat4>());
            }
            for (int i = 0; i < bones; ++i)
            {
                skeleton.inverseBindPose.push_back(in.Read<Math::Mat4>());
            }
            return skeleton;
        }

        AnimationClip ReadClip(const std::string& path)
        {
            BinaryReader in(path);
            const auto readTime = [&in]
            {
                const double seconds = in.Read<double>();
                constexpr double kLongest = 86400.0;
                if (!(std::fabs(seconds) <= kLongest))
                {
                    in.Fail("a time out of range");
                }
                return ToClipTime(seconds);
            };
            AnimationClip clip;
            clip.length = readTime();
            constexpr std::size_t kKeySize = sizeof(double) + 10 * sizeof(float);
            const int tracks = in.ReadCount(2 * sizeof(std::int32_t));
            for (int i = 0; i < tracks; ++i)
            {
                BoneTrack track;
                track.bone = in.Read<std::int32_t>();
                const int keys = in.ReadCount(kKeySize);
                for (int k = 0; k < keys; ++k)
                {
                    Keyframe key;
                    key.time = readTime();
                    key.translation = in.Read<Math::Vec3>();
                    key.rotation = in.Read<Math::Quat>();
                    key.scale = in.Read<Math::Vec3>();
                    if (k > 0 && key.time < track.keys.back().time)
                    {
                        in.Fail("its keys are not in the order of time");
                    }
                    track.keys.push_back(key);
                }
                if (!track.keys.empty())
                {
                    clip.tracks.push_back(std::move(track));
                }
            }
            return clip;
        }

        Math::Mat4 LocalTransform(const Math::Vec3& translation, const Math::Quat& rotation, const Math::Vec3& scale)
        {
            return Math::Scale(scale) * Math::Rotation(rotation) * Math::Translation(translation);
        }

        Math::Mat4 Sample(const BoneTrack& track, ClipTime time)
        {
            const Keyframe& first = track.keys.front();
            const Keyframe& last = track.keys.back();
            if (time <= first.time || time >= last.time)
            {
                const Keyframe& key = time <= first.time ? first : last;
                return LocalTransform(key.translation, key.rotation, key.scale);
            }
            // The first key at this time or later: a mixture of it and the one before.
            const auto next = std::ranges::lower_bound(track.keys, time, {}, &Keyframe::time);
            const Keyframe& a = *(next - 1);
            const Keyframe& b = *next;
            const float amount = static_cast<float>(static_cast<double>((time - a.time).count()) /
                                                    static_cast<double>((b.time - a.time).count()));
            return LocalTransform(Math::Lerp(a.translation, b.translation, amount),
                                  Math::Slerp(a.rotation, b.rotation, amount), Math::Lerp(a.scale, b.scale, amount));
        }
    }

    ClipTime ToClipTime(double seconds)
    {
        return ClipTime(static_cast<std::int64_t>(seconds * static_cast<double>(ClipTime::period::den)));
    }

    SkinnedModel::SkinnedModel(const std::string& descriptionPath)
    {
        const std::string folder = std::filesystem::path(descriptionPath).parent_path().generic_string() + "/";
        try
        {
            const Json description = Json::Parse(ReadFile(descriptionPath));
            skeleton_ = ReadSkeleton(folder + description.StringOr("skeleton", ""));
            if (const Json* parts = description.Find("parts"))
            {
                for (const Json& written : parts->Items())
                {
                    ModelPart part;
                    part.name = written.StringOr("name", "");
                    const std::string vertices = written.StringOr("vertices", "");
                    const std::string indices = written.StringOr("indices", "");
                    if (vertices.empty() || indices.empty())
                    {
                        continue;
                    }
                    const Json* stride = written.Find("vertexStride");
                    if (stride != nullptr && stride->Number() != sizeof(SkinnedVertex))
                    {
                        throw std::runtime_error("part '" + part.name + "' has vertices of another kind");
                    }
                    part.verticesFile = folder + vertices;
                    part.indicesFile = folder + indices;
                    if (const std::string texture = written.StringOr("texture", ""); !texture.empty())
                    {
                        part.textureFile = folder + texture;
                    }
                    if (const Json* color = written.Find("diffuseColor"))
                    {
                        const Json::Array& c = color->Items();
                        if (c.size() != 4)
                        {
                            throw std::runtime_error("part '" + part.name + "' has a colour without four numbers");
                        }
                        const auto at = [&c](std::size_t i) { return static_cast<float>(c[i].Number()); };
                        part.color = {at(0), at(1), at(2), at(3)};
                    }
                    parts_.push_back(std::move(part));
                }
            }
            if (const Json* animations = description.Find("animations"))
            {
                for (const Json& written : animations->Items())
                {
                    const std::string name = written.StringOr("name", "");
                    const std::string clip = written.StringOr("clip", "");
                    if (!name.empty() && !clip.empty())
                    {
                        clips_[name] = ReadClip(folder + clip);
                    }
                }
            }
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error(descriptionPath + ": " + error.what());
        }
    }

    void SkinnedModel::Upload()
    {
        std::map<std::string, std::shared_ptr<const Render::Texture>> textures; // parts may share one
        for (ModelPart& part : parts_)
        {
            const PartGeometry geometry = ReadPartGeometry(part);
            const std::vector<std::uint32_t> indices(geometry.indices.begin(), geometry.indices.end());
            part.mesh = std::make_shared<Render::Mesh>(std::as_bytes(std::span(geometry.vertices)),
                                                       Render::VertexLayout::Skinned, indices);
            if (!part.textureFile.empty())
            {
                auto& texture = textures[part.textureFile];
                if (texture == nullptr)
                {
                    texture = std::make_shared<Render::Texture>(Render::LoadPng(part.textureFile));
                }
                part.texture = texture;
            }
        }
    }

    PartGeometry ReadPartGeometry(const ModelPart& part)
    {
        PartGeometry geometry{ReadArray<SkinnedVertex>(part.verticesFile), ReadArray<std::uint16_t>(part.indicesFile)};
        if (std::ranges::any_of(geometry.indices, [&](std::uint16_t i) { return i >= geometry.vertices.size(); }))
        {
            throw std::runtime_error(part.indicesFile + ": names a vertex that is not there");
        }
        return geometry;
    }

    void SkinnedModel::Pose(const std::string& clipName, double seconds, bool loop, std::vector<Math::Mat4>& bones) const
    {
        const AnimationClip& clip = clips_.at(clipName);
        ClipTime time{0};
        if (clip.length > ClipTime::zero())
        {
            time = ToClipTime(seconds);
            if (loop)
            {
                time %= clip.length;
                if (time < ClipTime::zero())
                {
                    time += clip.length;
                }
            }
            else
            {
                time = std::clamp(time, ClipTime::zero(), clip.length);
            }
        }

        // Each bone from its parent, then from the model: the parents come first.
        std::vector<Math::Mat4> pose = skeleton_.bindPose;
        for (const BoneTrack& track : clip.tracks)
        {
            if (track.bone >= 0 && static_cast<std::size_t>(track.bone) < pose.size())
            {
                pose[static_cast<std::size_t>(track.bone)] = Sample(track, time);
            }
        }
        bones.resize(pose.size());
        for (std::size_t i = 0; i < pose.size(); ++i)
        {
            if (skeleton_.parents[i] >= 0)
            {
                pose[i] = pose[i] * pose[static_cast<std::size_t>(skeleton_.parents[i])];
            }
            bones[i] = skeleton_.inverseBindPose[i] * pose[i];
        }
    }
}
