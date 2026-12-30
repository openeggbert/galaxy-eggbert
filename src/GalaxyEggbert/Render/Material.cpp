#include <GalaxyEggbert/Render/Material.hpp>

#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Shader.hpp>

#include <algorithm>
#include <string>

namespace GalaxyEggbert::Render
{
    using Math::Mat4;
    using Math::Vec3;
    using Math::Vec4;

    namespace
    {
        // What the shader of a material can do: each combination in use is compiled on its own.
        enum Feature : unsigned
        {
            kTextured = 1,
            kColored = 2,
            kLit = 4,
            kSkinned = 8,
            kLeastAlpha = 16,
        };

        const char* const kVertexSource = R"(
layout(location = 0) in vec3 aPosition;
#ifdef LIT
layout(location = 1) in vec3 aNormal;
#endif
#ifdef COLORED
layout(location = 2) in vec4 aColor;
#endif
#ifdef TEXTURED
layout(location = 3) in vec2 aTexCoord;
out vec2 vTexCoord;
#endif
uniform mat4 uWorldViewProjection;
uniform vec4 uFogVector;
uniform highp vec4 uDiffuse;
out vec4 vColor;
out float vClear; // 1: no fog, 0: nothing but fog

#ifdef SKINNED
layout(location = 4) in vec4 aBoneWeights;
layout(location = 5) in vec4 aBoneIndices;
uniform vec4 uBones[216]; // three a bone: its matrix without the last column, turned on its side

mat4 SkinMatrix()
{
    int a = int(aBoneIndices.x) * 3;
    int b = int(aBoneIndices.y) * 3;
    int c = int(aBoneIndices.z) * 3;
    int d = int(aBoneIndices.w) * 3;
    vec4 x = uBones[a] * aBoneWeights.x;
    vec4 y = uBones[a + 1] * aBoneWeights.x;
    vec4 z = uBones[a + 2] * aBoneWeights.x;
    x += uBones[b] * aBoneWeights.y;
    y += uBones[b + 1] * aBoneWeights.y;
    z += uBones[b + 2] * aBoneWeights.y;
    x += uBones[c] * aBoneWeights.z + uBones[d] * aBoneWeights.w;
    y += uBones[c + 1] * aBoneWeights.z + uBones[d + 1] * aBoneWeights.w;
    z += uBones[c + 2] * aBoneWeights.z + uBones[d + 2] * aBoneWeights.w;
    return transpose(mat4(x, y, z, vec4(0.0, 0.0, 0.0, 1.0)));
}
#endif

#ifdef LIT
uniform mat4 uWorld;
uniform mat3 uNormalMatrix;
uniform vec3 uAmbient;
uniform vec3 uEmissive;
uniform vec3 uKeyDirection;
uniform vec3 uKeyDiffuse;
uniform vec3 uKeySpecular;
uniform vec3 uFillDirection;
uniform vec3 uFillDiffuse;
uniform vec3 uFillSpecular;
uniform vec3 uSpecular;
uniform float uSpecularPower;
uniform vec3 uEye;
out vec3 vShine;

float Shine(vec3 toEye, vec3 direction, vec3 normal, float facing)
{
    vec3 halfway = normalize(toEye - direction);
    return pow(max(dot(halfway, normal), 0.0) * step(0.0, facing), uSpecularPower);
}
#endif

void main()
{
#ifdef SKINNED
    mat4 skin = SkinMatrix();
    vec4 position = skin * vec4(aPosition, 1.0);
#else
    vec4 position = vec4(aPosition, 1.0);
#endif
    gl_Position = uWorldViewProjection * position;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w; // depth 0 to 1 is -1 to 1 in OpenGL
#ifdef TEXTURED
    vTexCoord = aTexCoord;
#endif
    vClear = 1.0 - clamp(dot(position, uFogVector), 0.0, 1.0);
#ifdef COLORED
    vec4 tint = aColor;
#else
    vec4 tint = vec4(1.0);
#endif

#ifdef LIT
#ifdef SKINNED
    // Two bones turned against each other can cancel a normal out; keep the still one then.
    vec3 turned = mat3(skin) * aNormal;
    float turnedLength = length(turned);
    vec3 own = turnedLength > 1e-6 ? turned / turnedLength : aNormal;
#else
    vec3 own = aNormal;
#endif
    vec3 normal = normalize(uNormalMatrix * own);
    vec3 toEye = normalize(uEye - (uWorld * position).xyz);
    float keyFacing = dot(normal, -uKeyDirection);
    float fillFacing = dot(normal, -uFillDirection);
    vec3 light = uAmbient + uKeyDiffuse * max(keyFacing, 0.0) + uFillDiffuse * max(fillFacing, 0.0);
    vColor = vec4(clamp((light * uDiffuse.rgb + uEmissive) * tint.rgb, 0.0, 1.0), uDiffuse.a * tint.a);
    vShine = clamp((Shine(toEye, uKeyDirection, normal, keyFacing) * uKeySpecular +
                    Shine(toEye, uFillDirection, normal, fillFacing) * uFillSpecular) * uSpecular, 0.0, 1.0);
#else
    vColor = clamp(tint * uDiffuse, 0.0, 1.0);
#endif
}
)";

        const char* const kFragmentSource = R"(
#ifdef TEXTURED
uniform sampler2D uTexture;
in vec2 vTexCoord;
#endif
#ifdef LEAST_ALPHA
uniform float uLeastAlpha;
#endif
#ifdef LIT
in vec3 vShine;
#endif
in vec4 vColor;
in float vClear;
uniform vec3 uFogColor;
out vec4 FragColor;

void main()
{
#ifdef TEXTURED
    FragColor = texture(uTexture, vTexCoord) * vColor;
#else
    FragColor = vColor;
#endif
#ifdef LIT
    FragColor.rgb += vShine * FragColor.a;
#endif
#ifdef LEAST_ALPHA
    if (FragColor.a < uLeastAlpha)
    {
        discard;
    }
#endif
    FragColor.rgb = mix(uFogColor * FragColor.a, FragColor.rgb, vClear);
}
)";

        // Dotted with a place in the mesh's space it gives how much of the fog lies before it.
        [[nodiscard]] Vec4 FogVector(const Fog& fog, const Mat4& worldView)
        {
            if (!fog.on)
            {
                return {};
            }
            if (fog.start == fog.end)
            {
                return {0.0f, 0.0f, 0.0f, 1.0f};
            }
            const float scale = 1.0f / (fog.start - fog.end);
            return {worldView.m[0][2] * scale, worldView.m[1][2] * scale, worldView.m[2][2] * scale,
                    (worldView.m[3][2] + fog.start) * scale};
        }

        // Turns normals as `world` turns surfaces: its left upper 3x3 inverted and turned on its side,
        // in GLSL's column order.
        [[nodiscard]] std::array<float, 9> NormalMatrix(const Mat4& world)
        {
            const float a = world.m[0][0], d = world.m[0][1], g = world.m[0][2];
            const float b = world.m[1][0], e = world.m[1][1], h = world.m[1][2];
            const float c = world.m[2][0], f = world.m[2][1], i = world.m[2][2];
            const float determinant = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
            const float scale = determinant != 0.0f ? 1.0f / determinant : 0.0f;
            return {(e * i - f * h) * scale,  -(b * i - c * h) * scale, (b * f - c * e) * scale,
                    -(d * i - f * g) * scale, (a * i - c * g) * scale,  -(a * f - c * d) * scale,
                    (d * h - e * g) * scale,  -(a * h - b * g) * scale, (a * e - b * d) * scale};
        }

        void SetLight(Program& program, const Light& light, const char* direction, const char* diffuse, const char* specular)
        {
            program.SetVec3(direction, light.direction);
            program.SetVec3(diffuse, light.on ? light.diffuse : Vec3{});
            program.SetVec3(specular, light.on ? light.specular : Vec3{});
        }

        void SetBones(Program& program, const std::vector<Mat4>& bones)
        {
            const std::size_t count = std::min(bones.size(), Material::kMostBones);
            std::array<Vec4, Material::kMostBones * 3> rows;
            for (std::size_t bone = 0; bone < count; ++bone)
            {
                for (std::size_t column = 0; column < 3; ++column)
                {
                    const auto& m = bones[bone].m;
                    rows[bone * 3 + column] = {m[0][column], m[1][column], m[2][column], m[3][column]};
                }
            }
            program.SetVec4s("uBones[0]", std::span(rows.data(), count * 3));
        }
    }

    Program& Device::MaterialProgram(unsigned features)
    {
        std::unique_ptr<Program>& program = materialPrograms_[features];
        if (!program)
        {
            std::string defines;
            const auto define = [&](Feature feature, const char* name)
            {
                if ((features & feature) != 0)
                {
                    defines += std::string("#define ") + name + "\n";
                }
            };
            define(kTextured, "TEXTURED");
            define(kColored, "COLORED");
            define(kLit, "LIT");
            define(kSkinned, "SKINNED");
            define(kLeastAlpha, "LEAST_ALPHA");
            program = std::make_unique<Program>(defines + kVertexSource, defines + kFragmentSource);
        }
        return *program;
    }

    void Material::Use(Device& device, VertexLayout layout, bool lines)
    {
        const bool skinned = layout == VertexLayout::Skinned;
        const bool textured = texture != nullptr && HasTexCoords(layout);
        const bool isLit = lit && HasNormals(layout);
        Program& program = device.MaterialProgram((textured ? kTextured : 0u) |
                                                  (vertexColors && HasColors(layout) ? kColored : 0u) |
                                                  (isLit ? kLit : 0u) | (skinned ? kSkinned : 0u) |
                                                  (leastAlpha > 0 ? kLeastAlpha : 0u));
        program.Use();

        const Math::Vec2 offset = device.PixelCenterOffset(lines);
        const Mat4 toScreen = world * view * projection * Math::Translation({offset.x, offset.y, 0.0f});
        program.SetMatrices("uWorldViewProjection", std::span(&toScreen, 1));

        const Vec3 color = isLit ? diffuse : diffuse + emissive;
        program.SetVec4("uDiffuse", {color.x * alpha, color.y * alpha, color.z * alpha, alpha});
        program.SetVec4("uFogVector", FogVector(fog, world * view));
        program.SetVec3("uFogColor", fog.color);
        if (textured)
        {
            device.BindTexture(0, *texture);
            program.SetInt("uTexture", 0);
        }
        if (leastAlpha > 0)
        {
            // Half a step under it: the card counts alpha in 256 steps.
            const float least = static_cast<float>(leastAlpha) / 255.0f - 0.5f / 255.0f;
            program.SetFloats("uLeastAlpha", std::span(&least, 1));
        }
        if (skinned)
        {
            SetBones(program, bones);
        }
        if (isLit)
        {
            program.SetMatrices("uWorld", std::span(&world, 1));
            program.SetMatrix3("uNormalMatrix", NormalMatrix(world));
            program.SetVec3("uEye", Math::Inverse(view).Translation());
            // The same light either way, but added up in another order and so rounded differently. The
            // models have always had it with their own light, everything else with the lamps'.
            program.SetVec3("uAmbient", skinned ? Vec3{} : ambient);
            program.SetVec3("uEmissive", (skinned ? emissive + ambient * diffuse : emissive) * alpha);
            program.SetVec3("uSpecular", specular);
            program.SetFloats("uSpecularPower", std::span(&specularPower, 1));
            SetLight(program, lights[0], "uKeyDirection", "uKeyDiffuse", "uKeySpecular");
            SetLight(program, lights[1], "uFillDirection", "uFillDiffuse", "uFillSpecular");
        }
    }
}
