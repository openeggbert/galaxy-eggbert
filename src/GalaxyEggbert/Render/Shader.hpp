#pragma once

#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/GpuResource.hpp>
#include <GalaxyEggbert/Render/Paint.hpp>

#include <array>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace GalaxyEggbert::Render
{
    class Texture;

    // A compiled pair of GLSL programs and the values of its uniforms, which stay until set again.
    // Setting a uniform the shader does not have, or whose value it never reads, does nothing.
    class Program : private GpuResource
    {
    public:
        // The sources without #version and precision lines: these differ between OpenGL and OpenGL ES
        // and are put before them here. Throws std::runtime_error with the compiler's message.
        Program(std::string vertexSource, std::string fragmentSource);
        ~Program() override;
        Program(const Program&) = delete;
        Program& operator=(const Program&) = delete;

        void Use() const;

        void SetInt(const char* name, int value);
        void SetFloats(const char* name, std::span<const float> values); // float, float[n]
        void SetVec2(const char* name, const Math::Vec2& value);
        void SetVec3(const char* name, const Math::Vec3& value);
        void SetVec4(const char* name, const Math::Vec4& value);
        void SetVec3s(const char* name, std::span<const Math::Vec3> values);
        void SetVec4s(const char* name, std::span<const Math::Vec4> values);
        void SetMatrix3(const char* name, const std::array<float, 9>& columns);
        void SetMatrices(const char* name, std::span<const Math::Mat4> values);

    private:
        enum class Kind { Int, Float, Vec2, Vec3, Vec4, Matrix3, Matrix4 };
        struct Value
        {
            Kind kind = Kind::Int;
            int integer = 0;
            std::vector<float> floats;
        };

        void OnContextLost() override;
        void OnContextRestored() override;
        void Create();
        [[nodiscard]] metagl::UniformLocation Find(const char* name);
        void Set(const char* name, Kind kind, int integer, std::span<const float> floats);
        static void Upload(metagl::UniformLocation location, Kind kind, int integer, std::span<const float> floats);

        std::string vertexSource_;
        std::string fragmentSource_;
        metagl::ProgramId id_;
        std::map<std::string, metagl::UniformLocation, std::less<>> locations_;
        std::map<std::string, Value, std::less<>> values_; // kept only when GpuResource::KeepsSources()
    };

    // A shader of the game's own. Its vertex source finds the attributes where VertexLayout.hpp says and
    // the matrices as `uniform mat4 World, View, Projection;`. It must turn the depth from the matrices'
    // 0 to 1 into OpenGL's -1 to 1 itself: gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
    class Shader final : public Paint
    {
    public:
        // nullptr, with a message in the log, when it does not compile: the game then does without.
        [[nodiscard]] static std::unique_ptr<Shader> Compile(const char* name, const std::string& vertexSource,
                                                             const std::string& fragmentSource);

        void SetInt(const char* name, int value) { program_.SetInt(name, value); }
        void SetFloat(const char* name, float value) { program_.SetFloats(name, std::span(&value, 1)); }
        void SetFloats(const char* name, std::span<const float> values) { program_.SetFloats(name, values); }
        void SetVec2(const char* name, float x, float y) { program_.SetVec2(name, {x, y}); }
        void SetVec3(const char* name, float x, float y, float z) { program_.SetVec3(name, {x, y, z}); }
        void SetVec3(const char* name, const Math::Vec3& value) { program_.SetVec3(name, value); }
        void SetVec4(const char* name, float x, float y, float z, float w) { program_.SetVec4(name, {x, y, z, w}); }
        void SetVec4(const char* name, const Math::Vec4& value) { program_.SetVec4(name, value); }
        void SetVec3s(const char* name, std::span<const Math::Vec3> values) { program_.SetVec3s(name, values); }
        void SetMatrix(const char* name, const Math::Mat4& value) { program_.SetMatrices(name, std::span(&value, 1)); }
        void SetMatrices(const char* name, std::span<const Math::Mat4> values) { program_.SetMatrices(name, values); }

        // Puts the texture in this unit at once; it stays there, for every shader, until another takes
        // its place. The shader's sampler must have been given the unit's number (SetInt).
        void SetTexture(Device& device, int unit, const Texture& texture);

        void Use(Device& device, VertexLayout layout, bool lines) override;

    private:
        Shader(const std::string& vertexSource, const std::string& fragmentSource);

        Program program_;
    };
}
