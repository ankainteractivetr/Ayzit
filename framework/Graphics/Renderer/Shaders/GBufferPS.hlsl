// =============================================================================
//
//  GBufferPS.hlsl — deferred geometry pixel stage
//
//  Resolves the metallic-roughness surface (base color, normal, metallic,
//  roughness, emissive, occlusion -- factor x optional texture) and writes it to
//  the three G-buffer targets the lighting pass reads. With a height map bound it
//  first shifts the UV by parallax-occlusion mapping (the view ray marched through
//  the height field), and derives a bump normal from the height gradient when no
//  normal map is present (learnopengl "Normal Mapping" / "Parallax Mapping"). The
//  surface is single-sided-safe: the normal is flipped toward the eye, so back
//  faces that the viewer never culls still shade correctly.
//
// =============================================================================

#include "GBufferShared.hlsli"

struct PSOutput
{
    float4 albedoAO      : SV_TARGET0;   // rgb albedo, a baked occlusion
    float4 normalRough   : SV_TARGET1;   // xyz world normal, w roughness
    float4 emissiveMetal : SV_TARGET2;   // rgb emissive, a metallic
};

float3 sampleNormalMap(float2 uv, float3x3 tbn)
{
    float3 sampled = gNormalTex.Sample(gSampler, uv).xyz * 2.0f - 1.0f;
    return normalize(mul(sampled, tbn));
}

// Bump mapping: a tangent-space normal from the height map's gradient (central
// differences), used when a surface has a height map but no dedicated normal map.
float3 sampleBumpNormal(float2 uv, float3x3 tbn)
{
    float2 e  = float2(0.002f, 0.0f);
    float  hL = gHeightTex.Sample(gSampler, uv - e.xy).r;
    float  hR = gHeightTex.Sample(gSampler, uv + e.xy).r;
    float  hD = gHeightTex.Sample(gSampler, uv - e.yx).r;
    float  hU = gHeightTex.Sample(gSampler, uv + e.yx).r;

    return normalize(mul(normalize(float3(hL - hR, hD - hU, 1.0f)), tbn));
}

float3 shadingNormal(float2 uv, float3x3 tbn, float3 geometric)
{
    float3 n = geometric;
    if (gTexFlags.y > 0.5f)
        n = sampleNormalMap(uv, tbn);
    else if (gControl.y > 0.5f)
        n = sampleBumpNormal(uv, tbn);

    return n;
}

float2 resolveMetalRough(float2 uv)
{
    float2 mr = float2(gParams.x, gParams.y);
    if (gTexFlags.z > 0.5f) {
        float4 tex = gMetalRoughTex.Sample(gSampler, uv);
        mr = float2(tex.b, tex.g);
    }

    return mr;
}

float3 resolveEmissive(float2 uv)
{
    float3 emissive = gEmissive.rgb;
    if (gTexFlags.w > 0.5f)
        emissive *= srgbToLinear(gEmissiveTex.Sample(gSampler, uv).rgb);   // emissive map is sRGB

    return emissive;
}

PSOutput PSMain(PSInput input)
{
    float3 T  = normalize(input.worldTan);
    float3 B  = normalize(input.worldBitan);
    float3 Ng = normalize(input.worldNrm);
    float3x3 tbn = float3x3(T, B, Ng);

    float3 V    = normalize(gCameraPos.xyz - input.worldPos);
    float3 vT   = float3(dot(V, T), dot(V, B), dot(V, Ng));
    float2 uv   = parallaxOcclusionUV(input.uv, vT);

    // Clip relief that the parallax march pushed past the tile edge. Without this the
    // wrapping sampler bleeds the opposite edge onto the silhouette at grazing angles.
    if (parallaxUvEscaped(uv))
        discard;

    float3 N = shadingNormal(uv, tbn, Ng);
    if (dot(N, V) < 0.0f)
        N = -N;

    float3 albedo = gBaseColor.rgb * input.color.rgb;
    if (gTexFlags.x > 0.5f)
        albedo *= srgbToLinear(gBaseColorTex.Sample(gSampler, uv).rgb);   // base-color map is sRGB

    float2 mr        = resolveMetalRough(uv);
    float  occlusion = (gParams.w > 0.5f) ? gOcclusionTex.Sample(gSampler, uv).r : 1.0f;

    PSOutput output;
    output.albedoAO      = float4(albedo, occlusion);
    output.normalRough   = float4(N, mr.y);
    output.emissiveMetal = float4(resolveEmissive(uv), mr.x);

    return output;
}
