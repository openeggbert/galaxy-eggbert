#include <GalaxyEggbert/Game/SceneShaders.hpp>
#include <GalaxyEggbert/Game/WaterWaves.hpp>

#include <GalaxyEggbert/Game/SurfaceShaders.hpp>
#include <GalaxyEggbert/Game/TerrainLighting.hpp>
#include <GalaxyEggbert/Game/UltraLogic.hpp>

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/Shader.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>


#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

namespace GalaxyEggbert::Game
{
    namespace
    {
        using Math::Mat4;
        using Math::Vec3;

        // ---- The shadow map's depth: kept in an RGBA8 target (sampleable everywhere, WebGL 2 too). ----
        const char* const kPack = R"(
vec4 PackDepth(float depth)
{
    vec4 e = fract(clamp(depth, 0.0, 0.999999) * vec4(1.0, 255.0, 65025.0, 16581375.0));
    return e - e.yzww * vec4(1.0 / 255.0, 1.0 / 255.0, 1.0 / 255.0, 0.0);
}
)";

        const char* const kDepthSolidVertex = R"(
layout(location = 0) in vec3 aPosition;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
out float vDepth;
void main()
{
    gl_Position = Projection * View * World * vec4(aPosition, 1.0);
    vDepth = gl_Position.z / gl_Position.w;
}
)";
        const char* const kDepthSolidFragment = R"(
in float vDepth;
out vec4 FragColor;
void main()
{
    FragColor = PackDepth(vDepth);
}
)";
        // The cutouts (position, baked colour, uv): their clear texels throw no shadow.
        const char* const kDepthCutoutVertex = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aTexCoord;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
out float vDepth;
out vec2 vUv;
void main()
{
    gl_Position = Projection * View * World * vec4(aPosition, 1.0);
    vDepth = gl_Position.z / gl_Position.w;
    vUv = aTexCoord;
}
)";
        const char* const kDepthCutoutFragment = R"(
uniform sampler2D uTexture;
in float vDepth;
in vec2 vUv;
out vec4 FragColor;
void main()
{
    if (texture(uTexture, vUv).a < 0.5) discard;
    FragColor = PackDepth(vDepth);
}
)";

        // ---- Skinning, as Assets::SkinnedModel's own shader: four weights, the bones' matrices by rows. ----
        const char* const kSkin = R"(
uniform mat4 uBones[56];
mat4 Skin(vec4 indices, vec4 weights)
{
    return uBones[int(indices.x)] * weights.x + uBones[int(indices.y)] * weights.y +
           uBones[int(indices.z)] * weights.z + uBones[int(indices.w)] * weights.w;
}
)";
        const char* const kDepthSkinnedVertex = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec2 aTexCoord;
layout(location = 4) in vec4 aWeights;
layout(location = 5) in vec4 aIndices;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
out float vDepth;
void main()
{
    vec4 local = Skin(aIndices, aWeights) * vec4(aPosition, 1.0);
    gl_Position = Projection * View * World * local;
    vDepth = gl_Position.z / gl_Position.w;
}
)";

        // ---- The main pass: the shadow lookup, the point lights and the material's fog. ----
        const char* const kLighting = R"(
uniform sampler2D uTexture;
uniform sampler2D uShadowMap;    // the near cascade (44 blocks round the target)
uniform sampler2D uShadowMapFar; // the far one (160 blocks, ahead of the camera)
uniform vec4 uShadow;          // on, the near map's texel, bias, how dark (0..1) a shadow makes the sun's part
uniform vec2 uShadowFar;       // the far map's texel, bias
uniform float uCascades;       // the `cascades` cheat: 1 tints by the cascade that shadows (CascadeTint)
uniform vec3 uFogColor;
uniform vec3 uFog;             // start, end, on
uniform vec3 uPointPos[8];
uniform vec3 uPointColor[8];
uniform float uPointRadius[8];
uniform int uPointCount;
in vec3 vWorld;
in float vDepth;
in vec4 vLightPos;
in vec4 vLightPosFar;
out vec4 FragColor;
float UnpackDepth(vec4 c)
{
    return dot(c, vec4(1.0, 1.0 / 255.0, 1.0 / 65025.0, 1.0 / 16581375.0));
}
// One map's light at p (its clip space): a 3x3 tent of comparisons, bilinearly weighted (16 samples),
// so a shadow's edge is soft, not stepped.
float Pcf(sampler2D map, vec3 p, float texel, float bias, vec2 slope)
{
    vec2 coord = (p.xy * 0.5 + 0.5) / texel - 0.5;
    vec2 base = floor(coord);
    vec2 f = coord - base;
    float lit = 0.0;
    for (int y = 0; y < 4; ++y)
    {
        float wy = y == 0 ? 1.0 - f.y : (y == 3 ? f.y : 1.0);
        for (int x = 0; x < 4; ++x)
        {
            float wx = x == 0 ? 1.0 - f.x : (x == 3 ? f.x : 1.0);
            vec2 uv = (base + vec2(float(x) - 1.0, float(y) - 1.0) + 0.5) * texel;
            float stored = UnpackDepth(texture(map, uv));
            // Compare each tap at the receiver's depth there. A constant bias large enough for
            // the whole filter on a sloping face loses contacts and small self-shadows.
            float receiver = p.z + dot(slope, uv - (p.xy * 0.5 + 0.5));
            lit += (receiver - bias <= stored ? 1.0 : 0.0) * wx * wy;
        }
    }
    return lit / 9.0;
}
// Receiver-plane depth gradient in shadow UV space. Evaluate before the cascade branches so
// neighbouring fragments supply derivatives even where they choose different cascades.
vec2 ReceiverSlope(vec3 p)
{
    vec3 dx = dFdx(p), dy = dFdy(p);
    float det = dx.x * dy.y - dx.y * dy.x;
    if (abs(det) < 1e-10) return vec2(0.0);
    return 2.0 * vec2(dy.y * dx.z - dx.y * dy.z, dx.x * dy.z - dy.x * dx.z) / det;
}
// How far inside a map's square p is (0 at its edge, 1 a tenth in).
float Inside(vec3 p)
{
    vec2 uv = p.xy * 0.5 + 0.5;
    if (uv.x <= 0.0 || uv.y <= 0.0 || uv.x >= 1.0 || uv.y >= 1.0 || p.z >= 1.0) return 0.0;
    vec2 edge = min(uv, 1.0 - uv);
    return clamp(min(edge.x, edge.y) * 10.0, 0.0, 1.0);
}
// 1 in the sun, down to 0 in shadow; the near map where it reaches, blended into the far one at its
// edge, 1 beyond both.
float SunLight()
{
    if (uShadow.x < 0.5) return 1.0;
    vec3 near = vLightPos.xyz / vLightPos.w;
    vec3 far = vLightPosFar.xyz / vLightPosFar.w;
    vec2 nearSlope = ReceiverSlope(near), farSlope = ReceiverSlope(far);
    float inNear = Inside(near);
    float inFar = Inside(far);
    float farLight = inFar > 0.0 ? mix(1.0, Pcf(uShadowMapFar, far, uShadowFar.x, uShadowFar.y, farSlope), inFar) : 1.0;
    if (inNear <= 0.0) return farLight;
    return mix(farLight, Pcf(uShadowMap, near, uShadow.y, uShadow.z, nearSlope), inNear);
}
// The point lights on a surface turned `n` (or facing them all when hasNormal is false).
vec3 PointLights(vec3 n, bool hasNormal)
{
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 8; ++i)
    {
        if (i >= uPointCount) break;
        vec3 toLight = uPointPos[i] - vWorld;
        float distance = length(toLight);
        float reach = clamp(1.0 - distance / uPointRadius[i], 0.0, 1.0);
        float facing = hasNormal ? max(0.0, dot(n, toLight / max(distance, 0.001))) : 0.6;
        sum += uPointColor[i] * reach * reach * facing;
    }
    return min(sum, vec3(0.9));
}
// The `cascades` cheat (brief E): the near cascade red, the far one green, each as much as SunLight()
// takes from it (the near's outer tenth fading into the far, the far's into none: the seams are the
// gradients), beyond both unchanged; over the finished colour (premultiplied by its alpha).
vec3 CascadeTint(vec3 color, float alpha)
{
    float inNear = Inside(vLightPos.xyz / vLightPos.w);
    float inFar = (1.0 - inNear) * Inside(vLightPosFar.xyz / vLightPosFar.w);
    float shown = inNear + inFar;
    if (shown <= 0.0) return color;
    vec3 tint = (vec3(1.0, 0.12, 0.08) * inNear + vec3(0.12, 1.0, 0.15) * inFar) / shown;
    return mix(color, tint * alpha, 0.55 * shown);
}
// Every main-pass program's last step: the fog, then the `cascades` cheat's tint. Off (uCascades 0,
// the same for every pixel of a draw) the tint's branch is never taken.
vec4 Fogged(vec4 color)
{
    if (uFog.z > 0.5)
    {
        float f = clamp((vDepth - uFog.x) / max(0.001, uFog.y - uFog.x), 0.0, 1.0);
        color.rgb = mix(color.rgb, uFogColor * color.a, f);
    }
    if (uCascades > 0.5 && uShadow.x > 0.5) color.rgb = CascadeTint(color.rgb, color.a);
    return color;
}
)";

        // The terrain, lit as a Material with the terrain light; the sun's part shadowed, the corners
        // occluded (vertex colour), the point lights added.
        std::string TerrainVertex(bool occluded, bool ultra = false)
        {
            std::string source = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
)";
            source += occluded ? "layout(location = 2) in vec4 aColor;\nlayout(location = 3) in vec2 aTexCoord;\n"
                               : "layout(location = 3) in vec2 aTexCoord;\n";
            source += R"(
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
uniform mat4 uLightViewProj;
uniform mat4 uLightViewProjFar;
out vec2 vUv;
out vec3 vNormal;
out vec3 vWorld;
out float vDepth;
out vec4 vLightPos;
out vec4 vLightPosFar;
out float vOcclusion;
void main()
{
    vec4 world = World * vec4(aPosition, 1.0);
    vec4 view = View * world;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
    vUv = aTexCoord;
    vNormal = mat3(World) * aNormal;
    vWorld = world.xyz;
    vDepth = -view.z;
    vLightPos = uLightViewProj * vec4(world.xyz + normalize(vNormal) * 0.04, 1.0);
    vLightPosFar = uLightViewProjFar * vec4(world.xyz + normalize(vNormal) * 0.12, 1.0);
)";
            if (ultra)
            {
                // Ultra: the baked colour whole (the light from around, UltraLogic.hpp's bake), as vGi.
                source = "out vec4 vGi;\n" + source;
                source += occluded ? "    vGi = aColor;\n" : "    vGi = vec4(0.5, 0.5, 0.5, 1.0);\n";
            }
            source += occluded ? "    vOcclusion = aColor.r;\n}\n" : "    vOcclusion = 1.0;\n}\n";
            return source;
        }
        const char* const kTerrainFragment = R"(
uniform vec3 uLightDir;
uniform vec2 uLight;           // ambient, diffuse
uniform float uDebug;          // GALAXY_EFFECTS_DEBUG: 1 the sun's shadow, 2 the occlusion
in vec2 vUv;
in vec3 vNormal;
in float vOcclusion;
void main()
{
    if (uDebug > 1.5 && uDebug < 2.5) { FragColor = vec4(vec3(vOcclusion), 1.0); return; }
    if (uDebug > 0.5 && uDebug < 1.5) { FragColor = vec4(vec3(SunLight()), 1.0); return; }
    vec4 tex = texture(uTexture, vUv);
    vec3 n = normalize(vNormal);
    float sun = max(0.0, dot(n, -uLightDir)) * mix(1.0, SunLight(), uShadow.w);
    vec3 light = (uLight.x + uLight.y * sun) * vOcclusion + PointLights(n, true);
    FragColor = Fogged(vec4(tex.rgb * light, tex.a));
}
)";

        // The cutouts: their light baked in the vertex colour (TerrainFaceBrightness, times the
        // occlusion); the sun's share of it darkened in shadow; their clear texels cut away.
        const char* const kCutoutVertex = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aTexCoord;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
uniform mat4 uLightViewProj;
uniform mat4 uLightViewProjFar;
out vec2 vUv;
out vec3 vWorld;
out float vDepth;
out vec4 vLightPos;
out vec4 vLightPosFar;
out vec4 vColor;
void main()
{
    vec4 world = World * vec4(aPosition, 1.0);
    vec4 view = View * world;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
    vUv = aTexCoord;
    vWorld = world.xyz;
    vDepth = -view.z;
    vLightPos = uLightViewProj * world;
    vLightPosFar = uLightViewProjFar * world;
    vColor = aColor;
}
)";
        const char* const kCutoutFragment = R"(
uniform vec2 uLight;
in vec2 vUv;
in vec4 vColor;
void main()
{
    vec4 tex = texture(uTexture, vUv);
    if (tex.a < 0.5) discard;
    float baked = vColor.r;
    float shade = mix(1.0, SunLight(), uShadow.w);
    float light = min(baked, uLight.x) + max(0.0, baked - uLight.x) * shade;
    FragColor = Fogged(vec4(tex.rgb * (light + PointLights(vec3(0.0, 1.0, 0.0), false)), 1.0));
}
)";

        // The models: Assets::SkinnedModel's own lighting (ambient, a key and a fill light, the key's
        // highlight), the key light darkened in the sun's shadow, the point lights added.
        const char* const kModelVertex = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec2 aTexCoord;
layout(location = 4) in vec4 aWeights;
layout(location = 5) in vec4 aIndices;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
uniform mat4 uLightViewProj;
uniform mat4 uLightViewProjFar;
out vec2 vUv;
out vec3 vNormal;
out vec3 vWorld;
out float vDepth;
out vec4 vLightPos;
out vec4 vLightPosFar;
out vec3 vLocal;
void main()
{
    vLocal = aPosition;
    mat4 skin = Skin(aIndices, aWeights);
    vec4 world = World * (skin * vec4(aPosition, 1.0));
    vec4 view = View * world;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
    vUv = aTexCoord;
    vNormal = mat3(World) * (mat3(skin) * aNormal);
    vWorld = world.xyz;
    vDepth = -view.z;
    vLightPos = uLightViewProj * vec4(world.xyz + normalize(vNormal) * 0.015, 1.0);
    vLightPosFar = uLightViewProjFar * vec4(world.xyz + normalize(vNormal) * 0.06, 1.0);
}
)";
        const char* const kModelFragment = R"(
uniform vec3 uAmbient;
uniform vec3 uKeyDir;
uniform vec3 uKeyColor;
uniform vec3 uKeySpecular;
uniform vec3 uFillDir;
uniform vec3 uFillColor;
uniform vec3 uDiffuse;
uniform vec3 uSpecular;
uniform vec3 uEmissive;
uniform vec2 uMaterial;        // specular power, alpha
uniform vec3 uEye;
// The part's Ray Dream material (ProceduralMaterial.hpp): layers, bump kind, bump amplitude, its threshold;
// the colours; each layer's pattern, scale, spacing, perturbation; the layers' axes and blends.
uniform vec4 uMatInfo;
uniform vec3 uMatColour0;
uniform vec3 uMatColour1;
uniform vec3 uMatColour2;
uniform vec4 uMatLayer0;
uniform vec4 uMatLayer1;
uniform vec4 uMatAxes;
in vec2 vUv;
in vec3 vNormal;
in vec3 vLocal;
float Hash3(vec3 p)
{
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
float Noise3(vec3 x)
{
    vec3 i = floor(x);
    vec3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(Hash3(i), Hash3(i + vec3(1.0, 0.0, 0.0)), f.x),
                   mix(Hash3(i + vec3(0.0, 1.0, 0.0)), Hash3(i + vec3(1.0, 1.0, 0.0)), f.x), f.y),
               mix(mix(Hash3(i + vec3(0.0, 0.0, 1.0)), Hash3(i + vec3(1.0, 0.0, 1.0)), f.x),
                   mix(Hash3(i + vec3(0.0, 1.0, 1.0)), Hash3(i + vec3(1.0, 1.0, 1.0)), f.x), f.y), f.z);
}
float Fbm(vec3 p)
{
    return (Noise3(p) * 0.5 + Noise3(p * 2.03) * 0.25 + Noise3(p * 4.01) * 0.125 + Noise3(p * 7.97) * 0.0625) / 0.9375;
}
// How much of a layer's colour shows (0..1): marble veins along its axis, wood rings round it, spots;
// bent by the noise, `blend` softening the edges. `rd` in Ray Dream units.
float Pattern(vec4 layer, float axis, float blend, vec3 rd)
{
    float noise = Fbm(rd / max(layer.y, 0.05));
    float along = axis < 0.5 ? rd.x : (axis < 1.5 ? rd.y : rd.z);
    float t;
    if (layer.x < 1.5)
    {
        t = 0.5 + 0.5 * sin(along * 6.2831853 / max(layer.z, 0.05) + layer.w * (noise - 0.5) * 6.2831853);
    }
    else if (layer.x < 2.5)
    {
        vec2 across = axis < 0.5 ? rd.yz : (axis < 1.5 ? rd.xz : rd.xy);
        t = fract(length(across) / max(layer.z, 0.05) + layer.w * (noise - 0.5));
        t = 1.0 - abs(t * 2.0 - 1.0);
    }
    else
    {
        t = noise;
    }
    float soft = max(0.03, 0.5 * blend);
    return smoothstep(0.5 - soft, 0.5 + soft, t);
}
// A surface's normal bent by a height field h over it (screen-space derivatives).
vec3 Bumped(vec3 n, float h)
{
    vec3 dpdx = dFdx(vWorld);
    vec3 dpdy = dFdy(vWorld);
    float dhdx = dFdx(h);
    float dhdy = dFdy(h);
    vec3 r1 = cross(dpdy, n);
    vec3 r2 = cross(n, dpdx);
    float det = dot(dpdx, r1);
    vec3 grad = sign(det) * (dhdx * r1 + dhdy * r2);
    return normalize(abs(det) * n - grad);
}
)";
        const char* const kModelMain = R"(void main()
{
    vec4 tex = texture(uTexture, vUv);
    vec3 n = normalize(vNormal);
    // A block is 21.116 Ray Dream units (the object models are in blocks).
    vec3 rd = vLocal * 21.116;
    if (uMatInfo.x > 0.5)
    {
        vec3 c = mix(uMatColour0, uMatColour1, Pattern(uMatLayer0, uMatAxes.x, uMatAxes.y, rd));
        if (uMatInfo.x > 1.5) c = mix(c, uMatColour2, Pattern(uMatLayer1, uMatAxes.z, uMatAxes.w, rd));
        tex.rgb = c;
    }
    if (uMatInfo.y > 0.5)
    {
        float h = uMatInfo.y < 1.5 ? smoothstep(uMatInfo.w - 0.06, uMatInfo.w + 0.06, Fbm(rd / 3.0))
                                   : Fbm(rd * 0.8);
        n = Bumped(n, h * uMatInfo.z * (uMatInfo.y < 1.5 ? 0.03 : 0.012));
    }
    float sun = mix(1.0, mix(0.4, 1.0, SunLight()), uShadow.w);
    float key = max(0.0, dot(n, -uKeyDir));
    vec3 diffuse = uAmbient + uKeyColor * key * sun + uFillColor * max(0.0, dot(n, -uFillDir));
    vec3 toEye = normalize(uEye - vWorld);
    float highlight = key > 0.0 ? pow(max(0.0, dot(n, normalize(-uKeyDir + toEye))), uMaterial.x) : 0.0;
    vec3 color = tex.rgb * (diffuse * uDiffuse + uEmissive + PointLights(n, true)) +
                 uKeySpecular * highlight * sun * uSpecular;
    FragColor = Fogged(vec4(color, tex.a * uMaterial.y));
}
)";

        // ---- Ultra's geometry pass (UltraFinish.hpp): what each pixel shows, before it is lit -- its normal
        // in view space (from the screen-space derivatives of its position: any vertex layout, the face's
        // own), its distance along the view and how much of a mirror it is (water). ----
        const char* const kGeometryCommon = R"(
uniform float uReflect;
in vec3 vView;
out vec4 FragColor;
vec2 OctEncode(vec3 n)
{
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    vec2 s = vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * s;
}
vec4 Geometry()
{
    vec3 n = normalize(cross(dFdx(vView), dFdy(vView)));
    return vec4(OctEncode(n), -vView.z, uReflect);
}
)";
        const char* const kGeometrySolidVertex = R"(
layout(location = 0) in vec3 aPosition;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
out vec3 vView;
void main()
{
    vec4 view = View * (World * vec4(aPosition, 1.0));
    vView = view.xyz;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
}
)";
        const char* const kGeometrySolidFragment = R"(
void main()
{
    FragColor = Geometry();
}
)";
        // The water's top in the geometry pass: its waves' normal (WaterWaves.hpp), so the reflections
        // ripple; its sides and the rest as Geometry() makes them.
        const char* const kGeometryWaterVertex = R"(
layout(location = 0) in vec3 aPosition;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
out vec3 vView;
out vec3 vWorldPos;
void main()
{
    vec4 world = World * vec4(aPosition, 1.0);
    vec4 view = View * world;
    vView = view.xyz;
    vWorldPos = world.xyz;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
}
)";
        const char* const kGeometryWaterFragment = R"(
uniform mat4 View;
uniform float uTime;
in vec3 vWorldPos;
void main()
{
    vec4 g = Geometry();
    vec3 n = normalize(cross(dFdx(vView), dFdy(vView)));
    vec3 up = mat3(View) * vec3(0.0, 1.0, 0.0);
    float along = dot(n, up);
    if (abs(along) > 0.7)
    {
        vec3 waved = mat3(View) * WaveNormal(vWorldPos.xz, uTime, -vView.z);
        g.xy = OctEncode(normalize(along > 0.0 ? waved : -waved));
    }
    FragColor = g;
}
)";
        const char* const kGeometryCutoutVertex = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aTexCoord;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
out vec3 vView;
out vec2 vUv;
void main()
{
    vec4 view = View * (World * vec4(aPosition, 1.0));
    vView = view.xyz;
    vUv = aTexCoord;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
}
)";
        const char* const kGeometryCutoutFragment = R"(
uniform sampler2D uTexture;
in vec2 vUv;
void main()
{
    if (texture(uTexture, vUv).a < 0.5) discard;
    FragColor = Geometry();
}
)";
        // The terrain's own: its texture coordinates for the atlas's surface map, its metal and its smoothness a mirror for the reflections (a
        // polished floor, a metal plate).
        const char* const kGeometryTerrainVertex = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 3) in vec2 aTexCoord;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
out vec3 vView;
out vec2 vUv;
void main()
{
    vec4 view = View * (World * vec4(aPosition, 1.0));
    vView = view.xyz;
    vUv = aTexCoord;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
}
)";
        const char* const kGeometryTerrainFragment = R"(
uniform sampler2D uSurfaceMap; // unit 4: roughness, metalness, cavity
in vec2 vUv;
void main()
{
    vec4 surface = texture(uSurfaceMap, vUv);
    float mirror = clamp(surface.g * (1.0 - surface.r) * 1.1 + max(0.0, 0.42 - surface.r) * 1.2, 0.0, 0.7);
    vec4 g = Geometry();
    FragColor = vec4(g.rgb, max(uReflect, mirror));
}
)";
        const char* const kGeometrySkinnedVertex = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec2 aTexCoord;
layout(location = 4) in vec4 aWeights;
layout(location = 5) in vec4 aIndices;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
out vec3 vView;
void main()
{
    vec4 view = View * (World * (Skin(aIndices, aWeights) * vec4(aPosition, 1.0)));
    vView = view.xyz;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
}
)";

        // ---- Ultra (UltraFinish.hpp): physically based light, in linear light, written as display colour
        // unclipped (the HDR target keeps what goes above 1). GGX (Trowbridge-Reitz) highlights with
        // Schlick's Fresnel and Smith's visibility; the sky's light from the world's background picture
        // (its irradiance as spherical harmonics, its reflection from ever softer levels by roughness, Karis'
        // analytic split-sum); the sun and the point lights as the other levels place them.
        const char* const kUltraLighting = R"(
uniform sampler2D uEnv;           // unit 3: the sky picture, its levels ever softer
uniform sampler2D uSurfaceMap;    // unit 4: roughness, metalness, cavity
uniform sampler2D uNormalMap;     // unit 5: the surface's normals (uv space)
uniform sampler2D uScreenOcclusion; // unit 6: r ambient, g contact shadow
uniform vec3 uSh[9];
uniform vec4 uEnvInfo;            // repeats, the levels' last, -, -
uniform vec4 uMaps;               // normal map, surface map, screen occlusion (on 1), -
uniform vec2 uScreenTexel;
uniform vec3 uSunDir;
uniform vec2 uSunLight;           // the sun's light, the sky's (multiplying the irradiance)
uniform vec3 uEyePos;
const float PI = 3.14159265;
vec3 ToLinear(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }
vec3 ToDisplay(vec3 c) { return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); }
vec3 Irradiance(vec3 n)
{
    vec3 e = uSh[0] * 0.282095;
    e += uSh[1] * (0.488603 * n.y) + uSh[2] * (0.488603 * n.z) + uSh[3] * (0.488603 * n.x);
    e += uSh[4] * (1.092548 * n.x * n.y) + uSh[5] * (1.092548 * n.y * n.z) + uSh[6] * (0.315392 * (3.0 * n.z * n.z - 1.0));
    e += uSh[7] * (1.092548 * n.x * n.z) + uSh[8] * (0.546274 * (n.x * n.x - n.y * n.y));
    return max(e, vec3(0.0)) * uSunLight.y;
}
vec3 Environment(vec3 d, float roughness)
{
    float wide = 6.2831853 / max(1.0, uEnvInfo.x);
    vec2 uv = vec2(atan(d.x, -d.z) / wide, 0.5 - asin(clamp(d.y, -1.0, 1.0)) / (wide * 0.75));
    return ToLinear(textureLod(uEnv, uv, roughness * uEnvInfo.y).rgb);
}
vec4 ScreenOcclusion()
{
    if (uMaps.z < 0.5) return vec4(1.0);
    return texelFetch(uScreenOcclusion, ivec2(gl_FragCoord.xy), 0);
}
// The normal map's normal on a surface turned n at uv (the frame from the screen-space derivatives).
vec3 NormalMapped(vec3 n, vec2 uv)
{
    if (uMaps.x < 0.5) return n;
    vec3 m = texture(uNormalMap, uv).xyz * 2.0 - 1.0;
    vec3 dp1 = dFdx(vWorld);
    vec3 dp2 = dFdy(vWorld);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, n);
    vec3 dp1perp = cross(n, dp1);
    vec3 t = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 b = dp2perp * duv1.y + dp1perp * duv2.y;
    float scale = max(dot(t, t), dot(b, b));
    if (scale <= 0.0) return n;
    scale = inversesqrt(scale);
    return normalize(t * (m.x * scale) + b * (m.y * scale) + n * m.z);
}
// What one light (from l) gives a surface: Lambert's diffuse and the GGX highlight, times n.l.
vec3 Direct(vec3 diffuse, vec3 f0, vec3 n, vec3 v, vec3 l, float a, float nv)
{
    float nl = max(dot(n, l), 0.0);
    if (nl <= 0.0) return vec3(0.0);
    vec3 h = normalize(l + v);
    float nh = max(dot(n, h), 0.0);
    float vh = max(dot(v, h), 0.0);
    vec3 f = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
    float a2 = a * a;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * d * d);
    float k = a * 0.5;
    float V = 0.25 / ((nl * (1.0 - k) + k) * (nv * (1.0 - k) + k));
    return (diffuse * (1.0 - f) + D * V * f * PI) * nl;
}
// Karis' analytic fit of the split-sum's scale and bias.
vec3 EnvironmentBrdf(vec3 f0, float roughness, float nv)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}
// A surface's light: albedo (linear), its normal, the way to the eye, roughness, metalness, its
// dielectric reflectance's scale (1: 4 %), the sun's share reaching it (shadow), the ambient's (occlusion)
// and the light from around (gi: 1 the open sky; the bake's colour).
vec3 Shade(vec3 albedo, vec3 n, vec3 v, float roughness, float metalness, float specular, float sun, float ao, vec3 gi)
{
    roughness = clamp(roughness, 0.04, 1.0);
    vec3 f0 = mix(vec3(0.04 * specular), albedo, metalness);
    vec3 diffuse = albedo * (1.0 - metalness);
    float a = roughness * roughness;
    float nv = max(dot(n, v), 0.0001);
    vec3 color = Direct(diffuse, f0, n, v, -uSunDir, a, nv) * (uSunLight.x * sun);
    for (int i = 0; i < 8; ++i)
    {
        if (i >= uPointCount) break;
        vec3 toLight = uPointPos[i] - vWorld;
        float distance = length(toLight);
        float reach = clamp(1.0 - distance / uPointRadius[i], 0.0, 1.0);
        if (reach <= 0.0) continue;
        color += Direct(diffuse, f0, n, v, toLight / max(distance, 0.001), a, nv) * ToLinear(uPointColor[i]) * (reach * reach * 1.4);
    }
    float sky = clamp(dot(gi, vec3(0.3333)), 0.0, 1.0);
    color += diffuse * Irradiance(n) * gi * ao;
    color += Environment(reflect(-v, n), roughness) * EnvironmentBrdf(f0, roughness, nv) * (ao * sky);
    return color;
}
)";

        // Ultra's terrain: the atlas's surface and normals, the sun shadowed and its contact shadow, the
        // baked light from around (vGi: its colour twice over, its occlusion) and the screen's occlusion.
        const char* const kTerrainUltraFragment = R"(
uniform float uDebug;
uniform sampler2D uReliefGi;  // unit 7: a relief chunk's light from around (TerrainGi.hpp ReliefChunkGi)
uniform vec4 uReliefGiBox;    // its lowest corner, on (w)
in vec2 vUv;
in vec3 vNormal;
in vec4 vGi;
// A relief's light from around: its chunk's faces round its cell as an ambient cube (each axis's face
// toward the normal, weighted by the normal's square along it), the bake's halving undone.
vec3 ReliefGi(vec3 n)
{
    ivec3 c = clamp(ivec3(floor(vWorld - n * 0.3 - uReliefGiBox.xyz)), ivec3(0), ivec3(7));
    vec3 w = n * n;
    int across = c.x + 8 * c.z;
    vec3 gx = texelFetch(uReliefGi, ivec2(across, c.y + 8 * (n.x > 0.0 ? 1 : 0)), 0).rgb;
    vec3 gy = texelFetch(uReliefGi, ivec2(across, c.y + 8 * (n.y > 0.0 ? 3 : 2)), 0).rgb;
    vec3 gz = texelFetch(uReliefGi, ivec2(across, c.y + 8 * (n.z > 0.0 ? 5 : 4)), 0).rgb;
    return (gx * w.x + gy * w.y + gz * w.z) * 2.0;
}
void main()
{
    vec4 tex = texture(uTexture, vUv);
    vec4 surface = uMaps.y > 0.5 ? texture(uSurfaceMap, vUv) : vec4(0.75, 0.0, 1.0, 1.0);
    vec3 n = NormalMapped(normalize(vNormal), vUv);
    vec4 screen = ScreenOcclusion();
    float sun = SunLight() * screen.g;
    vec3 gi = uReliefGiBox.w > 0.5 ? ReliefGi(normalize(vNormal)) : vGi.rgb * 2.0;
    if (uDebug > 2.5 && uDebug < 3.5) { FragColor = vec4(gi * 0.5, 1.0); return; }
    if (uDebug > 0.5 && uDebug < 2.5) { FragColor = vec4(vec3(uDebug > 1.5 ? vGi.a * screen.r : sun), 1.0); return; }
    vec3 v = normalize(uEyePos - vWorld);
    vec3 color = Shade(ToLinear(tex.rgb), n, v, surface.r, surface.g, 1.0, sun, vGi.a * screen.r * surface.b, gi);
    FragColor = Fogged(vec4(ToDisplay(color), tex.a));
}
)";

        // Ultra's models: the part's colour (its texture, its Ray Dream pattern, its tint), its surface
        // (uSurface: roughness, metalness, reflectance; from its Ray Dream shader or its specular power),
        // its glow (linear, above white: it blooms).
        const char* const kModelUltraMain = R"(
uniform vec4 uSurface;
uniform vec3 uGlow;
void main()
{
    vec4 tex = texture(uTexture, vUv);
    vec3 n = normalize(vNormal);
    vec3 rd = vLocal * 21.116;
    if (uMatInfo.x > 0.5)
    {
        vec3 c = mix(uMatColour0, uMatColour1, Pattern(uMatLayer0, uMatAxes.x, uMatAxes.y, rd));
        if (uMatInfo.x > 1.5) c = mix(c, uMatColour2, Pattern(uMatLayer1, uMatAxes.z, uMatAxes.w, rd));
        tex.rgb = c;
    }
    if (uMatInfo.y > 0.5)
    {
        float h = uMatInfo.y < 1.5 ? smoothstep(uMatInfo.w - 0.06, uMatInfo.w + 0.06, Fbm(rd / 3.0))
                                   : Fbm(rd * 0.8);
        n = Bumped(n, h * uMatInfo.z * (uMatInfo.y < 1.5 ? 0.03 : 0.012));
    }
    vec3 albedo = ToLinear(tex.rgb * uDiffuse);
    vec4 screen = ScreenOcclusion();
    vec3 v = normalize(uEyePos - vWorld);
    vec3 color = Shade(albedo, n, v, uSurface.x, uSurface.y, uSurface.z, SunLight() * screen.g, screen.r, vec3(1.0));
    color += albedo * ToLinear(uEmissive) + uGlow;
    FragColor = Fogged(vec4(ToDisplay(color), tex.a * uMaterial.y));
}
)";

        // The billboards (position, uv; the sprites' sheets), unlit as a Material draws them, darkened
        // where the sun's shadow falls on them: looked up a little toward the sun from the quad, past
        // the shadow the sprite throws itself.
        const char* const kSpriteVertex = R"(
layout(location = 0) in vec3 aPosition;
layout(location = 3) in vec2 aTexCoord;
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
uniform mat4 uLightViewProj;
uniform mat4 uLightViewProjFar;
uniform vec3 uLightDir;
out vec2 vUv;
out vec3 vWorld;
out float vDepth;
out vec4 vLightPos;
out vec4 vLightPosFar;
void main()
{
    vec4 world = World * vec4(aPosition, 1.0);
    vec4 view = View * world;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
    vUv = aTexCoord;
    vWorld = world.xyz;
    vDepth = -view.z;
    vec4 probe = vec4(world.xyz - uLightDir * 0.7, 1.0);
    vLightPos = uLightViewProj * probe;
    vLightPosFar = uLightViewProjFar * probe;
}
)";
        const char* const kSpriteFragment = R"(
uniform float uAlpha;
in vec2 vUv;
void main()
{
    vec4 tex = texture(uTexture, vUv);
    float shade = mix(1.0, mix(0.62, 1.0, SunLight()), uShadow.w);
    FragColor = Fogged(vec4(tex.rgb * shade, tex.a * uAlpha));
}
)";

        // Ultra's billboards (position, uv) and particles (position, colour, uv): lit as the rest at Ultra
        // -- the sun's whole light through its shadow (a cut-out stands across it whatever its turn), the
        // sky's irradiance from above times the light from around at it (SceneQuad::gi: in a cave as
        // dark as its floor), the point lights round it -- so in the open sun a sprite is as
        // drawn (the sun and the sky together make the classic's 1.05) and in shadow as dark as the
        // ground beside it. What shines (uGlow above 1: an explosion's fire, sparks, stars) is not lit:
        // its colour times uGlow, above white, so it blooms. The texture's colours are premultiplied:
        // ToDisplay(ToLinear(c) * k) is c * k^(1/2.2), its alpha kept.
        std::string SpriteUltraVertex(bool colored)
        {
            std::string source = colored ? "layout(location = 0) in vec3 aPosition;\n"
                                           "layout(location = 2) in vec4 aColor;\n"
                                           "layout(location = 3) in vec2 aTexCoord;\n"
                                         : "layout(location = 0) in vec3 aPosition;\n"
                                           "layout(location = 3) in vec2 aTexCoord;\n";
            source += R"(
uniform mat4 World;
uniform mat4 View;
uniform mat4 Projection;
uniform mat4 uLightViewProj;
uniform mat4 uLightViewProjFar;
uniform vec3 uLightDir;
out vec2 vUv;
out vec4 vColor;
out vec3 vWorld;
out float vDepth;
out vec4 vLightPos;
out vec4 vLightPosFar;
void main()
{
    vec4 world = World * vec4(aPosition, 1.0);
    vec4 view = View * world;
    gl_Position = Projection * view;
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
    vUv = aTexCoord;
)";
            source += colored ? "    vColor = aColor;\n" : "    vColor = vec4(1.0);\n";
            source += R"(
    vWorld = world.xyz;
    vDepth = -view.z;
    vec4 probe = vec4(world.xyz - uLightDir * 0.7, 1.0);
    vLightPos = uLightViewProj * probe;
    vLightPosFar = uLightViewProjFar * probe;
}
)";
            return source;
        }
        const char* const kSpriteUltraFragment = R"(
uniform float uAlpha;
uniform float uGlow;
uniform float uDebug; // 4: GALAXY_EFFECTS_DEBUG=sprites, the light it takes (halved), magenta what shines
uniform vec3 uGi;         // the light from around (SceneQuad::gi): the particles' group's, the marine's
uniform float uColorIsGi; // 1: the vertex colour is its light from around, halved (the billboards), no tint
in vec2 vUv;
in vec4 vColor;
void main()
{
    vec3 gi = uColorIsGi > 0.5 ? vColor.rgb * 2.0 : uGi;
    vec4 tex = texture(uTexture, vUv) * (uColorIsGi > 0.5 ? vec4(1.0) : vColor);
    vec3 albedo = ToLinear(tex.rgb);
    vec3 color;
    if (uGlow > 1.0)
    {
        color = albedo * uGlow;
    }
    else
    {
        vec3 light = vec3(uSunLight.x * SunLight()) + Irradiance(vec3(0.0, 1.0, 0.0)) * gi;
        for (int i = 0; i < 8; ++i)
        {
            if (i >= uPointCount) break;
            float reach = clamp(1.0 - length(uPointPos[i] - vWorld) / uPointRadius[i], 0.0, 1.0);
            light += ToLinear(uPointColor[i]) * (reach * reach * 0.8);
        }
        color = albedo * light;
        if (uDebug > 3.5) { FragColor = vec4(ToDisplay(light) * 0.5, tex.a * uAlpha); return; }
    }
    if (uDebug > 3.5) { FragColor = vec4(1.0, 0.0, 1.0, tex.a * uAlpha); return; }
    FragColor = Fogged(vec4(ToDisplay(color), tex.a * uAlpha));
}
)";

        Vec3 Normalized(const Vec3& v)
        {
            const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return length > 0.0f ? Vec3(v.x / length, v.y / length, v.z / length) : Vec3(0.0f, -1.0f, 0.0f);
        }
    }

    bool SceneShaders::Prepare()
    {
        if (m_tried)
        {
            return m_ready;
        }
        m_tried = true;
        const std::string pack = kPack;
        const std::string skin = kSkin;
        const std::string lighting = kLighting;
        m_depthSolid = Render::Shader::Compile("the shadow map (solid)", kDepthSolidVertex, pack + kDepthSolidFragment);
        m_depthCutout = Render::Shader::Compile("the shadow map (cutouts)", kDepthCutoutVertex, pack + kDepthCutoutFragment);
        m_depthSkinned = Render::Shader::Compile("the shadow map (models)", skin + kDepthSkinnedVertex,
                                             pack + kDepthSolidFragment);
        m_occluded = Render::Shader::Compile("the terrain shader", TerrainVertex(true), lighting + kTerrainFragment);
        m_lit = Render::Shader::Compile("the relief shader", TerrainVertex(false), lighting + kTerrainFragment);
        m_cutout = Render::Shader::Compile("the cutout shader", kCutoutVertex, lighting + kCutoutFragment);
        m_model = Render::Shader::Compile("the model shader", skin + kModelVertex,
                                      lighting + kModelFragment + kModelMain);
        m_sprite = Render::Shader::Compile("the sprite shader", kSpriteVertex, lighting + kSpriteFragment);
        m_ready = m_depthSolid && m_depthCutout && m_depthSkinned && m_occluded && m_lit && m_cutout && m_model && m_sprite;
        if (!m_ready)
        {
            return false;
        }
        for (auto* shader : {m_occluded.get(), m_lit.get(), m_cutout.get(), m_model.get(), m_sprite.get()})
        {
            shader->SetInt("uTexture", 0);
            shader->SetInt("uShadowMap", 1);
            shader->SetInt("uShadowMapFar", 2);
        }
        m_shadowSize = kShadowSize;
        // GALAXY_EFFECTS_DEBUG=shadow or =occlusion draws the terrain as that factor alone (grey).
        if (const char* debug = std::getenv("GALAXY_EFFECTS_DEBUG"))
        {
            // =gi (Ultra): the light from around, halved; =sprites (Ultra): the sprites' and particles'
            // light, halved (magenta: what shines).
            m_debug = std::string(debug) == "shadow"      ? 1.0f
                      : std::string(debug) == "occlusion" ? 2.0f
                      : std::string(debug) == "gi"        ? 3.0f
                      : std::string(debug) == "sprites"   ? 4.0f
                                                          : 0.0f;
        }
        try
        {
            for (auto& map : m_shadowMaps)
            {
                map = std::make_unique<Render::RenderTarget>(m_shadowSize, m_shadowSize, Render::ColorFormat::Rgba8,
                                                             Render::DepthFormat::Depth24);
            }
        }
        catch (const std::exception& error)
        {
            std::cout << "GalaxyEggbert: 3D effects: no shadow map (" << error.what() << ")." << std::endl;
            for (auto& map : m_shadowMaps)
            {
                map.reset();
            }
        }
        return m_ready;
    }

    void SceneShaders::BeginShadowPass(Render::Device& device, const SceneFrame& frame, int cascade)
    {
        if (cascade == 0)
        {
            m_shadowValid = false;
        }
        auto& map = m_shadowMaps[static_cast<std::size_t>(cascade)];
        if (!m_ready || !map)
        {
            m_casting = false;
            return;
        }
        // The sun (TerrainLighting.hpp's light) looking from far up its way, orthographic: the near
        // cascade 44 blocks across round the camera's target, the far one 160 blocks across, ahead of
        // the camera; each moved by whole texels only, so the shadows do not crawl as Blupi walks.
        const auto& light = kTerrainLight;
        const Vec3 direction = Normalized(Vec3(light.directionX, light.directionY, light.directionZ));
        Vec3 focus = frame.camera.target;
        float span = kNearSpan;
        if (cascade == 1)
        {
            Vec3 ahead(frame.camera.target.x - frame.camera.position.x, 0.0f,
                          frame.camera.target.z - frame.camera.position.z);
            const float length = std::sqrt(ahead.x * ahead.x + ahead.z * ahead.z);
            if (length > 0.001f)
            {
                focus = focus + ahead * (kFarSpan * 0.3f / length);
            }
            span = kFarSpan;
        }
        constexpr float kBack = 120.0f;
        Mat4 view = Math::LookAt(focus - direction * kBack, focus, Vec3(0.0f, 1.0f, 0.0f));
        const float texel = span / static_cast<float>(m_shadowSize);
        const Vec3 centre = Math::TransformPoint(focus, view);
        const float snapX = std::floor(centre.x / texel) * texel - centre.x;
        const float snapY = std::floor(centre.y / texel) * texel - centre.y;
        view = view * Math::Translation(snapX, snapY, 0.0f);
        const Mat4 projection = Math::Orthographic(span, span, 1.0f, 260.0f);
        m_lightViewProjection[static_cast<std::size_t>(cascade)] = view * projection;
        m_cascadeSpan[static_cast<std::size_t>(cascade)] = span;

        device.SetTarget(map.get());
        device.Clear(Math::Colors::White); // the farthest depth there is
        for (auto* shader : {m_depthSolid.get(), m_depthCutout.get(), m_depthSkinned.get()})
        {
            shader->world = Mat4::Identity();
            shader->view = view;
            shader->projection = projection;
        }
        m_casting = true;
        if (cascade == static_cast<int>(kCascades) - 1)
        {
            m_farReady = true;
        }
        m_shadowValid = m_farReady;
    }

    void SceneShaders::EndShadowPass(Render::Device& device)
    {
        device.SetTarget(nullptr);
        m_casting = false;
    }

    Math::Vec3 SceneShaders::SunDirection()
    {
        const auto& light = kTerrainLight;
        return Normalized(Vec3(light.directionX, light.directionY, light.directionZ));
    }

    Render::Shader& SceneShaders::SpriteWith(Render::Device& device, const Render::Texture* texture, float alpha, float glow, const Vec3& gi)
    {
        if (auto* ultra = UltraSprite(device, m_ultraSprite.get(), texture, glow))
        {
            ultra->SetFloat("uAlpha", alpha);
            ultra->SetVec3("uGi", gi.x, gi.y, gi.z);
            ultra->SetFloat("uColorIsGi", 0.0f);
            return *ultra;
        }
        if (texture != nullptr)
        {
            m_sprite->SetTexture(device, 0, *texture);
        }
        m_sprite->SetFloat("uAlpha", alpha);
        return *m_sprite;
    }

    void SceneShaders::SetReliefGi(Render::Device& device, const Render::Texture* table, const Vec3& boxMin)
    {
        if (!m_ultraActive)
        {
            return;
        }
        if (table != nullptr)
        {
            m_ultraLit->SetTexture(device, 7, *table);
            m_ultraLit->SetVec4("uReliefGiBox", boxMin.x, boxMin.y, boxMin.z, 1.0f);
        }
        else
        {
            m_ultraLit->SetVec4("uReliefGiBox", 0.0f, 0.0f, 0.0f, 0.0f);
        }
    }

    Render::Shader* SceneShaders::UltraParticleWith(Render::Device& device, const Render::Texture* texture, float glow, const Vec3& gi,
                                                           bool colorIsGi, float alpha)
    {
        auto* ultra = UltraSprite(device, m_ultraParticle.get(), texture, glow);
        if (ultra != nullptr)
        {
            ultra->SetFloat("uAlpha", alpha);
            ultra->SetVec3("uGi", gi.x, gi.y, gi.z);
            ultra->SetFloat("uColorIsGi", colorIsGi ? 1.0f : 0.0f);
        }
        return ultra;
    }

    Render::Shader* SceneShaders::UltraSprite(Render::Device& device, Render::Shader* shader, const Render::Texture* texture, float glow)
    {
        if (!m_ultraActive || shader == nullptr)
        {
            return nullptr;
        }
        if (texture != nullptr)
        {
            shader->SetTexture(device, 0, *texture);
        }
        // The shadow maps again: the textures are bound as they are set, and the passes since may have
        // taken their units.
        if (m_shadowValid)
        {
            shader->SetTexture(device, 1, m_shadowMaps[0]->Color());
            shader->SetTexture(device, 2, m_shadowMaps[1]->Color());
        }
        shader->SetFloat("uGlow", glow);
        return shader;
    }

    void SceneShaders::SetBones(Render::Shader& shader, const std::vector<Mat4>& bones)
    {
        shader.SetMatrices("uBones", bones);
    }

    Render::Shader* SceneShaders::SkinnedCaster(const std::vector<Mat4>& bones, const Mat4& world)
    {
        if (!m_casting || bones.empty() || bones.size() > static_cast<std::size_t>(kMaxBones))
        {
            return nullptr;
        }
        m_depthSkinned->world = world;
        SetBones(*m_depthSkinned, bones);
        return m_depthSkinned.get();
    }

    void SceneShaders::SetCommon(Render::Device& device, Render::Shader& shader)
    {
        const auto& frame = *m_frame;
        const auto& effects = frame.effects;
        shader.view = frame.camera.view;
        shader.projection = frame.camera.projection;
        shader.SetMatrix("uLightViewProj", m_lightViewProjection[0]);
        shader.SetMatrix("uLightViewProjFar", m_lightViewProjection[1]);
        const float texel = 1.0f / static_cast<float>(m_shadowSize);
        // Receiver-plane comparisons cover the filter's slope; only a small residual depth bias
        // remains (orthographic depth range 259 blocks: 0.021 near, 0.078 far).
        shader.SetVec4("uShadow", m_shadowValid ? 1.0f : 0.0f, texel, 0.00008f, 0.55f);
        shader.SetVec2("uShadowFar", texel, 0.0003f);
        shader.SetFloat("uCascades", effects.cascades && m_shadowValid ? 1.0f : 0.0f);
        if (m_shadowValid)
        {
            shader.SetTexture(device, 1, m_shadowMaps[0]->Color());
            shader.SetTexture(device, 2, m_shadowMaps[1]->Color());
        }
        shader.SetVec3("uFogColor", effects.fogColor.x, effects.fogColor.y, effects.fogColor.z);
        shader.SetVec3("uFog", effects.fogStart, effects.fogEnd, effects.enabled ? 1.0f : 0.0f);
        std::array<Vec3, kMaxLights> positions{};
        std::array<Vec3, kMaxLights> colors{};
        std::array<float, kMaxLights> radii{};
        const int count = std::min(static_cast<int>(effects.lights.size()), kMaxLights);
        for (std::size_t i = 0; i < static_cast<std::size_t>(count); ++i)
        {
            const auto& light = effects.lights[i];
            positions[i] = light.position;
            colors[i] = light.color;
            radii[i] = std::max(0.01f, light.radius);
        }
        shader.SetVec3s("uPointPos", positions);
        shader.SetVec3s("uPointColor", colors);
        shader.SetFloats("uPointRadius", radii);
        shader.SetInt("uPointCount", count);
    }

    void SceneShaders::SetFrame(Render::Device& device, const SceneFrame& frame, const Render::Material& terrain,
                                const UltraSceneAssets* ultra)
    {
        m_frame = &frame;
        m_ultraActive = false;
        if (!m_ready)
        {
            return;
        }
        if (ultra != nullptr && frame.effects.ultra)
        {
            PrepareUltra();
            m_ultraActive = m_ultraReady;
        }
        // The shadow map holds packed depth: read it texel by texel, never blended.
        device.state.samplers[1] = Render::Sampler::PointClamp;
        device.state.samplers[2] = Render::Sampler::PointClamp;
        const auto& light = kTerrainLight;
        const Vec3 direction = Normalized(Vec3(light.directionX, light.directionY, light.directionZ));
        for (auto* shader : {m_occluded.get(), m_lit.get(), m_cutout.get()})
        {
            SetCommon(device, *shader);
            shader->world = terrain.world;
            if (auto* texture = terrain.texture)
            {
                shader->SetTexture(device, 0, *texture);
            }
            shader->SetVec3("uLightDir", direction.x, direction.y, direction.z);
            shader->SetVec2("uLight", light.ambient, light.diffuse);
            shader->SetFloat("uDebug", m_debug);
        }
        SetCommon(device, *m_sprite);
        m_sprite->world = Mat4::Identity();
        m_sprite->SetVec3("uLightDir", direction.x, direction.y, direction.z);
        SetCommon(device, *m_model);
        const auto& eye = frame.camera.position;
        m_model->SetVec3("uEye", eye.x, eye.y, eye.z);
        if (m_ultraActive)
        {
            for (auto* shader : {m_ultraOccluded.get(), m_ultraLit.get()})
            {
                SetCommon(device, *shader);
                shader->world = terrain.world;
                if (auto* texture = terrain.texture)
                {
                    shader->SetTexture(device, 0, *texture);
                }
                shader->SetFloat("uDebug", m_debug);
            }
            SetCommon(device, *m_ultraModel);
            for (auto* shader : {m_ultraSprite.get(), m_ultraParticle.get()})
            {
                if (shader == nullptr) continue;
                SetCommon(device, *shader);
                shader->world = Mat4::Identity();
                shader->SetVec3("uLightDir", direction.x, direction.y, direction.z);
                shader->SetFloat("uDebug", m_debug);
            }
            SetUltra(device, *ultra);
        }
    }

    bool SceneShaders::PrepareUltra()
    {
        if (!m_ready)
        {
            return false;
        }
        if (!m_ultraTried)
        {
            // Ultra's programs: the same vertex shaders (the terrain's with its baked colour whole).
            m_ultraTried = true;
            const std::string lighting = std::string(kLighting) + kUltraLighting;
            const std::string skin = kSkin;
            m_ultraOccluded = Render::Shader::Compile("Ultra's terrain shader", TerrainVertex(true, true),
                                                  lighting + kTerrainUltraFragment);
            m_ultraLit = Render::Shader::Compile("Ultra's relief shader", TerrainVertex(false, true),
                                             lighting + kTerrainUltraFragment);
            m_ultraModel = Render::Shader::Compile("Ultra's model shader", skin + kModelVertex,
                                               lighting + kModelFragment + kModelUltraMain);
            m_geometrySolid = Render::Shader::Compile("Ultra's geometry pass (solid)", kGeometrySolidVertex,
                                                  std::string(kGeometryCommon) + kGeometrySolidFragment);
            m_geometryCutout = Render::Shader::Compile("Ultra's geometry pass (cutouts)", kGeometryCutoutVertex,
                                                   std::string(kGeometryCommon) + kGeometryCutoutFragment);
            m_geometrySkinned = Render::Shader::Compile("Ultra's geometry pass (models)", skin + kGeometrySkinnedVertex,
                                                    std::string(kGeometryCommon) + kGeometrySolidFragment);
            m_geometryOccluded = Render::Shader::Compile("Ultra's geometry pass (terrain)", kGeometryTerrainVertex,
                                                     std::string(kGeometryCommon) + kGeometryTerrainFragment);
            m_geometryLit = Render::Shader::Compile("Ultra's geometry pass (reliefs)", kGeometryTerrainVertex,
                                                std::string(kGeometryCommon) + kGeometryTerrainFragment);
            m_geometryWater = Render::Shader::Compile("Ultra's geometry pass (water)", kGeometryWaterVertex,
                                                  std::string(kGeometryCommon) + kWaterWavesGlsl + kGeometryWaterFragment);
            m_ultraReady = m_ultraOccluded && m_ultraLit && m_ultraModel && m_geometrySolid && m_geometryCutout &&
                           m_geometrySkinned && m_geometryOccluded && m_geometryLit;
            // The sprites' and particles': where they do not compile, High's sprite shader and the plain material.
            m_ultraSprite = Render::Shader::Compile("Ultra's sprite shader", SpriteUltraVertex(false),
                                                lighting + kSpriteUltraFragment);
            m_ultraParticle = Render::Shader::Compile("Ultra's particle shader", SpriteUltraVertex(true),
                                                  lighting + kSpriteUltraFragment);
            if (m_ultraReady)
            {
                for (auto* shader : {m_ultraOccluded.get(), m_ultraLit.get(), m_ultraModel.get(), m_ultraSprite.get(),
                                     m_ultraParticle.get()})
                {
                    if (shader == nullptr) continue;
                    shader->SetInt("uTexture", 0);
                    shader->SetInt("uShadowMap", 1);
                    shader->SetInt("uShadowMapFar", 2);
                    shader->SetInt("uEnv", 3);
                    shader->SetInt("uSurfaceMap", 4);
                    shader->SetInt("uNormalMap", 5);
                    shader->SetInt("uScreenOcclusion", 6);
                    shader->SetInt("uReliefGi", 7);
                }
                m_white = Render::Texture(Render::Image(1, 1, Math::Colors::White));
            }
        }
        return m_ultraReady;
    }

    bool SceneShaders::BeginGeometry(const SceneFrame& frame)
    {
        if (!Prepare() || !PrepareUltra())
        {
            return false;
        }
        for (auto* shader : {m_geometrySolid.get(), m_geometryCutout.get(), m_geometrySkinned.get(), m_geometryOccluded.get(),
                             m_geometryLit.get()})
        {
            shader->world = Mat4::Identity();
            shader->view = frame.camera.view;
            shader->projection = frame.camera.projection;
            shader->SetFloat("uReflect", 0.0f);
        }
        if (m_geometryWater)
        {
            m_geometryWater->world = Mat4::Identity();
            m_geometryWater->view = frame.camera.view;
            m_geometryWater->projection = frame.camera.projection;
            m_geometryWater->SetFloat("uTime", frame.effects.seconds);
        }
        m_geometryCutout->SetInt("uTexture", 0);
        m_geometryOccluded->SetInt("uSurfaceMap", 4);
        m_geometryLit->SetInt("uSurfaceMap", 4);
        return true;
    }

    Render::Shader* SceneShaders::SkinnedGeometry(const std::vector<Mat4>& bones, const Mat4& world)
    {
        if (!m_ultraReady || bones.empty() || bones.size() > static_cast<std::size_t>(kMaxBones))
        {
            return nullptr;
        }
        m_geometrySkinned->world = world;
        SetBones(*m_geometrySkinned, bones);
        return m_geometrySkinned.get();
    }

    void SceneShaders::SetUltra(Render::Device& device, const UltraSceneAssets& ultra)
    {
        const auto& frame = *m_frame;
        const Vec3 sun = SunDirection();
        const auto& eye = frame.camera.position;
        // The background's wraps round the horizon, as WorldRenderer::DrawBackground lays it.
        constexpr float kTwoPi = 6.28318530718f;
        const float horizontalFov = 2.0f * std::atan(std::tan(frame.camera.fieldOfView * 0.5f) * frame.camera.aspectRatio);
        const float repeats = std::max(1.0f, std::round(kTwoPi / std::max(horizontalFov, 0.01f)));
        for (auto* shader : {m_ultraOccluded.get(), m_ultraLit.get(), m_ultraModel.get()})
        {
            shader->SetVec3("uSunDir", sun.x, sun.y, sun.z);
            shader->SetVec2("uSunLight", kUltraSun, 1.0f);
            shader->SetVec3("uEyePos", eye.x, eye.y, eye.z);
            shader->SetVec3s("uSh", ultra.irradiance);
            shader->SetVec4("uEnvInfo", repeats, static_cast<float>(std::max(0, ultra.environmentLevels - 1)), 0.0f, 0.0f);
            m_ultraScreenOcclusion = ultra.screenOcclusion != nullptr;
            shader->SetVec4("uMaps", ultra.terrainNormals != nullptr ? 1.0f : 0.0f,
                                   ultra.terrainSurface != nullptr ? 1.0f : 0.0f,
                                   ultra.screenOcclusion != nullptr ? 1.0f : 0.0f, 0.0f);
            shader->SetVec2("uScreenTexel", 1.0f / static_cast<float>(device.Width()),
                            1.0f / static_cast<float>(device.Height()));
            shader->SetTexture(device, 3, ultra.environment != nullptr ? *ultra.environment : m_white);
            if (shader != m_ultraModel.get() && ultra.terrainAlbedo != nullptr)
            {
                shader->SetTexture(device, 0, *ultra.terrainAlbedo); // the atlas, finer
            }
            shader->SetTexture(device, 4, ultra.terrainSurface != nullptr ? *ultra.terrainSurface : m_white);
            shader->SetTexture(device, 5, ultra.terrainNormals != nullptr ? *ultra.terrainNormals : m_white);
            shader->SetTexture(device, 6, ultra.screenOcclusion != nullptr ? *ultra.screenOcclusion : m_white);
        }
        for (auto* shader : {m_ultraSprite.get(), m_ultraParticle.get()})
        {
            if (shader == nullptr) continue;
            shader->SetVec3("uSunDir", sun.x, sun.y, sun.z);
            shader->SetVec2("uSunLight", kUltraSun, 1.0f);
            shader->SetVec3s("uSh", ultra.irradiance);
            shader->SetVec4("uMaps", 0.0f, 0.0f, 0.0f, 0.0f);
        }
        auto& samplers = device.state.samplers;
        samplers[3] = Render::Sampler::LinearSky; // blended between its levels
        samplers[4] = Render::Sampler::LinearWrap;
        samplers[5] = Render::Sampler::LinearWrap;
        samplers[6] = Render::Sampler::PointClamp;
        samplers[7] = Render::Sampler::PointClamp;
    }

    void SceneShaders::SetPartMaterial(const ProceduralMaterial* material)
    {
        auto& shader = Model();
        if (m_ultraActive)
        {
            // Ultra: the part's surface from its Ray Dream shader (else the model's, PrepareModel's), its glow.
            if (material != nullptr && material->hasSurface)
            {
                const auto surface = SurfaceFromRayDream(material->highlight, material->shininess, material->reflection);
                shader.SetVec4("uSurface", surface.roughness, surface.metalness, surface.specular, 0.0f);
                shader.SetVec3("uGlow", material->glow.x * 2.5f, material->glow.y * 2.5f, material->glow.z * 2.5f);
            }
            else
            {
                shader.SetVec4("uSurface", m_modelSurface.roughness, m_modelSurface.metalness, m_modelSurface.specular,
                                      0.0f);
                shader.SetVec3("uGlow", 0.0f, 0.0f, 0.0f);
            }
        }
        if (material == nullptr || (!material->hasColour && material->bump == MaterialBump::None))
        {
            shader.SetVec4("uMatInfo", 0.0f, 0.0f, 0.0f, 0.0f);
            return;
        }
        const float layers = material->hasColour ? static_cast<float>(std::max(1, material->layerCount)) : 0.0f;
        const float hasLayers = material->hasColour && material->layerCount > 0 ? layers : 0.0f;
        shader.SetVec4("uMatInfo", hasLayers, static_cast<float>(material->bump), material->bumpAmplitude,
                              material->bumpThreshold);
        const auto& c0 = material->colour;
        shader.SetVec3("uMatColour0", c0.x, c0.y, c0.z);
        float axes[4] = {0.0f, 0.5f, 0.0f, 0.5f};
        const char* const colours[2] = {"uMatColour1", "uMatColour2"};
        const char* const params[2] = {"uMatLayer0", "uMatLayer1"};
        for (int i = 0; i < 2; ++i)
        {
            const auto& layer = material->layers[static_cast<std::size_t>(std::min(i, std::max(0, material->layerCount - 1)))];
            shader.SetVec3(colours[i], layer.colour.x, layer.colour.y, layer.colour.z);
            shader.SetVec4(params[i], static_cast<float>(layer.pattern), layer.scale, layer.spacing,
                                  layer.perturbation);
            axes[i * 2] = static_cast<float>(layer.axis);
            axes[i * 2 + 1] = layer.blend;
        }
        shader.SetVec4("uMatAxes", axes[0], axes[1], axes[2], axes[3]);
    }

    Render::Shader& SceneShaders::LitWith(Render::Device& device, const Render::Texture* texture, const Mat4& world)
    {
        auto& lit = *Lit();
        if (m_ultraActive)
        {
            // Another texture than the atlas (the cubes, the grass): the atlas's maps do not fit it.
            lit.SetVec4("uMaps", 0.0f, 0.0f, m_ultraScreenOcclusion ? 1.0f : 0.0f, 0.0f);
        }
        lit.world = world;
        if (texture != nullptr)
        {
            lit.SetTexture(device, 0, *texture);
        }
        return lit;
    }

    bool SceneShaders::PrepareModel(Render::Material& stock, const std::vector<Mat4>& bones, const Mat4& world,
                                    float alpha, bool tinted, const Vec3& tint)
    {
        if (!m_ready || bones.empty() || bones.size() > static_cast<std::size_t>(kMaxBones))
        {
            return false;
        }
        auto& shader = Model();
        shader.world = world;
        SetBones(shader, bones);
        const auto ambient = stock.ambient;
        shader.SetVec3("uAmbient", ambient.x, ambient.y, ambient.z);
        const auto setLight = [&](const Render::Light& light, const char* direction, const char* color,
                                  const char* specular) {
            const bool on = light.on;
            const Vec3 d = Normalized(light.direction);
            const Vec3 c = on ? light.diffuse : Vec3();
            shader.SetVec3(direction, d.x, d.y, d.z);
            shader.SetVec3(color, c.x, c.y, c.z);
            if (specular != nullptr)
            {
                const Vec3 s = on ? light.specular : Vec3();
                shader.SetVec3(specular, s.x, s.y, s.z);
            }
        };
        setLight(stock.lights[0], "uKeyDir", "uKeyColor", "uKeySpecular");
        setLight(stock.lights[1], "uFillDir", "uFillColor", nullptr);
        const Vec3 diffuse = tinted ? tint : stock.diffuse;
        const Vec3 specular = tinted ? Vec3() : stock.specular;
        const Vec3 emissive = stock.emissive;
        shader.SetVec3("uDiffuse", diffuse.x, diffuse.y, diffuse.z);
        shader.SetVec3("uSpecular", specular.x, specular.y, specular.z);
        shader.SetVec3("uEmissive", emissive.x, emissive.y, emissive.z);
        shader.SetVec2("uMaterial", std::max(1.0f, stock.specularPower), alpha);
        if (m_ultraActive)
        {
            m_modelSurface = SurfaceFromSpecularPower(stock.specularPower);
        }
        return true;
    }
}
