#include <GalaxyEggbert/Render/Shader.hpp>

#include <GalaxyEggbert/Render/Device.hpp>

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace GalaxyEggbert::Render
{
    using namespace metagl;

    namespace
    {
        [[nodiscard]] std::string Preamble()
        {
            return SupportsDesktopOpenGL() ? "#version 330 core\n" : "#version 300 es\nprecision highp float;\n";
        }

        [[nodiscard]] std::string LogOf(ShaderId shader)
        {
            GLint length = 0;
            glGetShaderiv(shader, ShaderParameter::InfoLogLength, &length);
            std::string log(static_cast<std::size_t>(std::max(length, 1)), '\0');
            glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), &length, log.data());
            log.resize(static_cast<std::size_t>(std::max(length, 0)));
            return log;
        }

        [[nodiscard]] std::string LogOf(ProgramId program)
        {
            GLint length = 0;
            glGetProgramiv(program, ProgramParameter::InfoLogLength, &length);
            std::string log(static_cast<std::size_t>(std::max(length, 1)), '\0');
            glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), &length, log.data());
            log.resize(static_cast<std::size_t>(std::max(length, 0)));
            return log;
        }

        [[nodiscard]] ShaderId CompileOne(ShaderType type, const std::string& source)
        {
            const ShaderId shader = glCreateShader(type);
            glShaderSource(shader, std::string_view(source));
            glCompileShader(shader);
            GLint compiled = 0;
            glGetShaderiv(shader, ShaderParameter::CompileStatus, &compiled);
            if (compiled == 0)
            {
                const std::string log = LogOf(shader);
                glDeleteShader(shader);
                throw std::runtime_error((type == ShaderType::Vertex ? "vertex shader: " : "fragment shader: ") + log);
            }
            return shader;
        }
    }

    Program::Program(std::string vertexSource, std::string fragmentSource)
        : vertexSource_(std::move(vertexSource)), fragmentSource_(std::move(fragmentSource))
    {
        Create();
    }

    Program::~Program()
    {
        if (CanUseGl())
        {
            glDeleteProgram(id_);
        }
    }

    void Program::Create()
    {
        if (!CanUseGl())
        {
            return; // OnContextRestored() makes it
        }
        const ShaderId vertex = CompileOne(ShaderType::Vertex, Preamble() + vertexSource_);
        ShaderId fragment;
        try
        {
            fragment = CompileOne(ShaderType::Fragment, Preamble() + fragmentSource_);
        }
        catch (...)
        {
            glDeleteShader(vertex);
            throw;
        }
        id_ = glCreateProgram();
        glAttachShader(id_, vertex);
        glAttachShader(id_, fragment);
        glLinkProgram(id_);
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        GLint linked = 0;
        glGetProgramiv(id_, ProgramParameter::LinkStatus, &linked);
        if (linked == 0)
        {
            const std::string log = LogOf(id_);
            glDeleteProgram(id_);
            id_ = {};
            throw std::runtime_error("linking: " + log);
        }
    }

    void Program::OnContextLost()
    {
        id_ = {};
        locations_.clear();
    }

    void Program::OnContextRestored()
    {
        Create();
        if (id_.value == 0)
        {
            return;
        }
        glUseProgram(id_);
        for (const auto& [name, value] : values_)
        {
            Upload(Find(name.c_str()), value.kind, value.integer, value.floats);
        }
    }

    void Program::Use() const
    {
        if (CanUseGl())
        {
            glUseProgram(id_);
        }
    }

    UniformLocation Program::Find(const char* name)
    {
        if (const auto known = locations_.find(std::string_view(name)); known != locations_.end())
        {
            return known->second;
        }
        const UniformLocation location = glGetUniformLocation(id_, name);
        locations_.emplace(name, location);
        return location;
    }

    void Program::Set(const char* name, Kind kind, int integer, std::span<const float> floats)
    {
        if (KeepsSources())
        {
            Value& value = values_[name];
            value.kind = kind;
            value.integer = integer;
            value.floats.assign(floats.begin(), floats.end());
        }
        if (!CanUseGl())
        {
            return;
        }
        glUseProgram(id_); // a uniform belongs to the program in use
        Upload(Find(name), kind, integer, floats);
    }

    void Program::Upload(UniformLocation location, Kind kind, int integer, std::span<const float> floats)
    {
        if (location.value < 0)
        {
            return;
        }
        const float* data = floats.data();
        const auto countOf = [&](std::size_t each) { return static_cast<GLsizei>(floats.size() / each); };
        switch (kind)
        {
            case Kind::Int: glUniform1i(location, integer); break;
            case Kind::Float: glUniform1fv(location, countOf(1), data); break;
            case Kind::Vec2: glUniform2fv(location, countOf(2), data); break;
            case Kind::Vec3: glUniform3fv(location, countOf(3), data); break;
            case Kind::Vec4: glUniform4fv(location, countOf(4), data); break;
            case Kind::Matrix3: glUniformMatrix3fv(location, countOf(9), GL_FALSE, data); break;
            // A Mat4's rows are GLSL's columns: `Projection * View * World * position` in a shader is
            // `position * World * View * Projection` here.
            case Kind::Matrix4: glUniformMatrix4fv(location, countOf(16), GL_FALSE, data); break;
        }
    }

    void Program::SetInt(const char* name, int value) { Set(name, Kind::Int, value, {}); }
    void Program::SetFloats(const char* name, std::span<const float> values) { Set(name, Kind::Float, 0, values); }
    void Program::SetVec2(const char* name, const Math::Vec2& v) { Set(name, Kind::Vec2, 0, std::array{v.x, v.y}); }
    void Program::SetVec3(const char* name, const Math::Vec3& v) { Set(name, Kind::Vec3, 0, std::array{v.x, v.y, v.z}); }

    void Program::SetVec4(const char* name, const Math::Vec4& v)
    {
        Set(name, Kind::Vec4, 0, std::array{v.x, v.y, v.z, v.w});
    }

    void Program::SetVec3s(const char* name, std::span<const Math::Vec3> values)
    {
        static_assert(sizeof(Math::Vec3) == 3 * sizeof(float));
        Set(name, Kind::Vec3, 0, {reinterpret_cast<const float*>(values.data()), values.size() * 3});
    }

    void Program::SetVec4s(const char* name, std::span<const Math::Vec4> values)
    {
        static_assert(sizeof(Math::Vec4) == 4 * sizeof(float));
        Set(name, Kind::Vec4, 0, {reinterpret_cast<const float*>(values.data()), values.size() * 4});
    }

    void Program::SetMatrix3(const char* name, const std::array<float, 9>& columns)
    {
        Set(name, Kind::Matrix3, 0, columns);
    }

    void Program::SetMatrices(const char* name, std::span<const Math::Mat4> values)
    {
        static_assert(sizeof(Math::Mat4) == 16 * sizeof(float));
        Set(name, Kind::Matrix4, 0, {reinterpret_cast<const float*>(values.data()), values.size() * 16});
    }

    // "invariant": every shader computes a vertex's place exactly as the others do. The edges that
    // differently painted things share would fight in depth otherwise.
    Shader::Shader(const std::string& vertexSource, const std::string& fragmentSource)
        : program_("invariant gl_Position;\n" + vertexSource, fragmentSource)
    {
    }

    std::unique_ptr<Shader> Shader::Compile(const char* name, const std::string& vertexSource,
                                            const std::string& fragmentSource)
    {
        try
        {
            return std::unique_ptr<Shader>(new Shader(vertexSource, fragmentSource));
        }
        catch (const std::exception& error)
        {
            std::cout << "GalaxyEggbert: 3D effects: " << name << " did not compile: " << error.what() << std::endl;
            return nullptr;
        }
    }

    void Shader::SetTexture(Device& device, int unit, const Texture& texture)
    {
        device.BindTexture(unit, texture);
    }

    void Shader::Use(Device&, VertexLayout, bool)
    {
        SetMatrix("World", world);
        SetMatrix("View", view);
        SetMatrix("Projection", projection);
    }
}
