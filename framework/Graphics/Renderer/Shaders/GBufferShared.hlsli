// =============================================================================
//
//  GBufferShared.hlsli — shared surface for Ayzit's deferred G-buffer shaders
//
//  The constant buffers, vertex/pixel interface and the skinning the geometry
//  stage builds on. The pixel stage writes the metallic-roughness G-buffer the
//  deferred lighting pass later reads (learnopengl "Deferred Shading", RTR4 §20).
//
//  Matrix convention matches the C++ side: every matrix arrives transposed and is
//  read with mul(vector, matrix), reproducing the DirectXMath row-vector math.
//  Skinning is linear-blend over four influences; the tangent basis travels to the
//  pixel stage for normal mapping.
//
// =============================================================================

#ifndef AYZIT_GBUFFER_SHARED_HLSLI
#define AYZIT_GBUFFER_SHARED_HLSLI

#define AYZIT_MAX_BONES 256

cbuffer Frame : register(b0)
{
    float4x4 gViewProj;
    float4   gCameraPos;
};

cbuffer Object : register(b1)
{
    float4x4 gWorld;
    float4x4 gWorldInvTrans;
    float4   gBaseColor;
    float4   gEmissive;
    float4   gParams;     // x metallic, y roughness, z skinned, w hasOcclusion
    float4   gTexFlags;   // x hasBaseColor, y hasNormal, z hasMetallicRough, w hasEmissive
    float4   gControl;    // x heightScale, y hasHeight, z POM layers, w _
};

cbuffer Bones : register(b2)
{
    float4x4 gBones[AYZIT_MAX_BONES];
};

Texture2D    gBaseColorTex : register(t0);
Texture2D    gNormalTex    : register(t1);
Texture2D    gMetalRoughTex: register(t2);
Texture2D    gEmissiveTex  : register(t3);
Texture2D    gOcclusionTex : register(t4);
Texture2D    gHeightTex    : register(t5);
SamplerState gSampler      : register(s0);

// Decode an sRGB-authored color to linear so lighting happens in linear space and the
// resolve pass's gamma round-trips it (learnopengl "Gamma Correction", RTR4 §5.6). The
// exact piecewise sRGB EOTF -- applied only to color maps (base color, emissive), never
// to normal / metallic-roughness / occlusion / height, which already store linear data.
float3 srgbToLinear(float3 c)
{
    float3 lo = c / 12.92f;
    float3 hi = pow(max((c + 0.055f) / 1.055f, 0.0f), 2.4f);   // max() guards pow's negative-base warning

    return lerp(hi, lo, step(c, 0.04045f));
}

// Push the vertex out along its normal by the height map (learnopengl "Displacement
// Mapping"), gated by gControl. Sampled at an explicit LOD (no derivatives in a VS).
float3 applyDisplacement(float3 position, float3 normal, float2 uv)
{
    float3 result = position;
    if (gControl.y >= 0.5f) {
        float height = gHeightTex.SampleLevel(gSampler, uv, 0).r;
        result = position + normalize(normal) * height * gControl.x;
    }

    return result;
}

// March the view ray (tangent space) through the height field and return the shifted UV,
// with one interpolation step to soften the silhouette (learnopengl "Parallax Mapping").
float2 marchParallax(float2 uv, float3 viewTangent)
{
    float layers     = max(gControl.z, 1.0f);
    float layerDepth = 1.0f / layers;
    float2 delta     = (viewTangent.xy / max(viewTangent.z, 0.1f)) * gControl.x / layers;

    float2 currentUv = uv;
    float  walked    = 0.0f;
    float  mapDepth  = 1.0f - gHeightTex.SampleLevel(gSampler, currentUv, 0).r;

    [loop]
    while (walked < mapDepth) {
        currentUv -= delta;
        mapDepth   = 1.0f - gHeightTex.SampleLevel(gSampler, currentUv, 0).r;
        walked    += layerDepth;
    }

    float2 prevUv = currentUv + delta;
    float  after  = mapDepth - walked;
    float  before = (1.0f - gHeightTex.SampleLevel(gSampler, prevUv, 0).r) - walked + layerDepth;

    return lerp(currentUv, prevUv, after / (after - before));
}

// Parallax-occlusion mapping, a pass-through when no height map is bound.
float2 parallaxOcclusionUV(float2 uv, float3 viewTangent)
{
    return (gControl.y < 0.5f) ? uv : marchParallax(uv, viewTangent);
}

// True when the parallax march walked the UV off the unit tile. The G-buffer
// sampler wraps, so an off-tile UV would smear the far edge of the albedo/normal
// map onto the silhouette at grazing angles -- the caller discards those fragments
// to clip the relief cleanly (learnopengl "Parallax Mapping"). Gated to the height
// path; without a height map the UV is the untouched original and stays on-surface.
bool parallaxUvEscaped(float2 shiftedUv)
{
    bool escaped = false;   // initialized up front: a single return keeps FXC's flow analysis happy (X4000)
    if (gControl.y >= 0.5f)
        escaped = any(shiftedUv < 0.0f) || any(shiftedUv > 1.0f);

    return escaped;
}

struct VSInput
{
    float3 position    : POSITION;
    float3 normal      : NORMAL;
    float3 tangent     : TANGENT;
    float3 bitangent   : BITANGENT;
    float2 uv          : TEXCOORD0;
    float4 color       : COLOR0;
    uint4  boneIndices : BLENDINDICES0;
    float4 boneWeights : BLENDWEIGHT0;
};

struct PSInput
{
    float4 clip      : SV_POSITION;
    float3 worldPos  : POSITION;
    float3 worldNrm  : NORMAL;
    float3 worldTan  : TANGENT;
    float3 worldBitan: BITANGENT;
    float2 uv        : TEXCOORD0;
    float4 color     : COLOR0;
};

// Accumulate the four-bone linear blend for one attribute (w = 1 for a position,
// 0 for a direction). The caller divides a position by the weight sum.
float4 blendBones(VSInput input, float3 value, float w)
{
    float4 result = float4(0.0f, 0.0f, 0.0f, 0.0f);

    [unroll]
    for (int i = 0; i < 4; ++i)
        result += input.boneWeights[i] * mul(float4(value, w), gBones[input.boneIndices[i]]);

    return result;
}

// Linear-blend skinning over the position + tangent basis. gParams.z flags a skinned
// draw; an unskinned mesh (or a stray unweighted vertex) passes through to gWorld.
void applySkin(VSInput input, out float3 position, out float3 normal, out float3 tangent, out float3 bitangent)
{
    position  = input.position;
    normal    = input.normal;
    tangent   = input.tangent;
    bitangent = input.bitangent;

    float weightSum = dot(input.boneWeights, float4(1.0f, 1.0f, 1.0f, 1.0f));
    if (gParams.z < 0.5f || weightSum < 1e-4f)
        return;

    position  = blendBones(input, input.position, 1.0f).xyz / weightSum;
    normal    = blendBones(input, input.normal, 0.0f).xyz;
    tangent   = blendBones(input, input.tangent, 0.0f).xyz;
    bitangent = blendBones(input, input.bitangent, 0.0f).xyz;
}

#endif // AYZIT_GBUFFER_SHARED_HLSLI
