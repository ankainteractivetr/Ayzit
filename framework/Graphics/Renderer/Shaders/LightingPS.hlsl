// =============================================================================
//
//  LightingPS.hlsl — deferred lighting pixel stage
//
//  A fullscreen pass that reads the G-buffer + depth, reconstructs each pixel's
//  world position from depth and the inverse view-projection, and shades it with
//  Cook-Torrance PBR for one directional light plus a flat ambient term (image-
//  based lighting joins in a later phase). learnopengl "Deferred Shading" + "PBR".
//
//  Output is LINEAR HDR into the float scene target: highlights keep their energy
//  above 1.0 so bloom and the resolve pass's tone-map + gamma work on real radiance.
//
// =============================================================================

#include "PbrShared.hlsli"

cbuffer Lighting : register(b0)
{
    float4x4 gInvViewProj;
    float4x4 gSunViewProj;     // world -> sun clip (orthographic), sun-shadow lookup
    float4x4 gSpotViewProj;    // world -> spot clip (perspective), spot-shadow lookup
    float4   gCameraPos;
    float4   gSunDir;          // toward the fixed sun, world space
    float4   gSunColor;        // rgb color, a = intensity
    float4   gSpotPos;         // camera-spot position (the eye, offset off-axis into a key light)
    float4   gSpotDir;         // camera-spot axis (camera forward), world space
    float4   gSpotColor;       // rgb color, a = intensity
    float4   gSpotParams;      // x cosInner, y cosOuter, z range, w refDist
    uint4    gModeParams;      // x shading mode: 0 lit, 1 unlit, 2 lighting-only
};

// Shading modes the on-viewport Render menu selects (RTR4 debug visualizations).
static const uint k_shadeLit          = 0u;
static const uint k_shadeUnlit        = 1u;   // base color + emissive, no lighting
static const uint k_shadeLightingOnly = 2u;   // lighting on a neutral clay (detail lighting)

Texture2D    gAlbedoAO      : register(t0);
Texture2D    gNormalRough   : register(t1);
Texture2D    gEmissiveMetal : register(t2);
Texture2D    gDepth         : register(t3);
Texture2D    gSsao          : register(t4);
TextureCube  gIrradiance    : register(t5);   // diffuse IBL (convolved environment)
TextureCube  gEnvironment   : register(t6);   // specular IBL (environment reflection)
Texture2D    gCameraShadow  : register(t7);   // camera-light depth
Texture2D    gSunShadow     : register(t8);   // fixed-sun depth
SamplerState gPoint         : register(s0);
SamplerState gLinear        : register(s1);

static const float k_shadowTexel = 1.0f / 2048.0f;   // matches the shadow map size

// The neutral studio gray the background reads as when the skybox is off (the skybox
// pass overwrites it when on). Linear, so the resolve pass's tone-map + gamma land it on
// a soft light gray -- the Unreal-style empty viewport -- rather than a black void.
static const float3 k_background = float3(0.20f, 0.21f, 0.23f);

// How much of the sky's diffuse a sun-FACING surface keeps when the sun is fully blocked:
// the occluder covers the brightest sky chunk, but the surface still sees the rest of the
// dome, so its indirect light floors here rather than at black (RTR4 §11.3.4 directional AO).
static const float k_skyShadowFloor = 0.5f;

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

// Clip-space (NDC) from the screen uv + sampled depth, unprojected to world space.
float3 reconstructWorld(float2 uv, float depth)
{
    float4 ndc   = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f);
    float4 world = mul(ndc, gInvViewProj);

    return world.xyz / world.w;
}

// How much baked sky-diffuse survives where the sun is occluded. nDotSun weights it: a
// sun-facing normal loses the bright baked sun disk (floors at k_skyShadowFloor); a back-
// facing one barely saw it, so it stays near 1. Energy-aware, never 0 (RTR4 §11.3.4).
float skyOcclusion(float sunVis, float nDotSun)
{
    float facingFloor = lerp(1.0f, k_skyShadowFloor, saturate(nDotSun));

    return lerp(facingFloor, 1.0f, sunVis);
}

// Lagarde/Frostbite horizon specular occlusion (RTR4 §11.3.4): rough cavities lose ambient
// reflection while open + smooth surfaces keep it. The saturate guards pow() against a NaN
// that would propagate through bloom; it returns 1 at ao = 1, so open metals are untouched.
float specularOcclusion(float nDotV, float ao, float roughness)
{
    return saturate(pow(saturate(nDotV + ao), exp2(-16.0f * roughness - 1.0f)) - 1.0f + ao);
}

// Diffuse irradiance + a Fresnel-weighted environment reflection (the ambient/indirect
// term). The diffuse integrates the whole sky, so it is dimmed by the AO and by the sun's
// visibility (skyOcclusion); the specular is one mirror ray, dimmed by the horizon term only.
float3 imageBasedAmbient(float3 N, float3 V, float3 sunL, float3 albedo,
                         float metallic, float roughness, float sunVis, float ao)
{
    float  nDotV = max(dot(N, V), 0.0f);
    float3 f0    = reflectanceAt(albedo, metallic);
    float3 f     = fresnelSchlickRoughness(nDotV, f0, roughness);
    float3 kd    = (1.0f - f) * (1.0f - metallic);

    float  skyOcc   = skyOcclusion(sunVis, dot(N, sunL));
    float3 diffuse  = gIrradiance.SampleLevel(gLinear, N, 0).rgb * albedo * (ao * skyOcc);
    float3 specular = gEnvironment.SampleLevel(gLinear, reflect(-V, N), 0).rgb * f
                    * specularOcclusion(nDotV, ao, roughness);

    return kd * diffuse + specular;
}

// 3x3 PCF shadow lookup (learnopengl "Shadow Mapping", RTR4 §7.4) against one light's
// shadow map: project the world position into that light's clip, then average nine depth
// comparisons. Returns 1 (lit) outside the frustum. A slope-scaled bias keeps grazing
// surfaces from self-shadowing. The map + its view-projection are passed in so the two
// directional lights share one routine (SM 5.1 resource parameters).
float shadowFactor(float3 worldPos, float3 N, float3 L, float4x4 lightViewProj, Texture2D shadowMap)
{
    float4 clip = mul(float4(worldPos, 1.0f), lightViewProj);
    float3 ndc  = clip.xyz / clip.w;
    float2 uv   = ndc.xy * float2(0.5f, -0.5f) + 0.5f;

    // clip.w > 0 first: a PERSPECTIVE (spot) projection gives w < 0 behind the eye, which
    // flips ndc and would pass a bogus in-frustum test. (Orthographic w is always 1.)
    float result = 1.0f;   // outside the light frustum stays lit
    if (clip.w > 0.0f && all(uv >= 0.0f) && all(uv <= 1.0f) && ndc.z <= 1.0f) {
        float current = ndc.z - max(0.0015f * (1.0f - dot(N, L)), 0.0004f);
        float lit = 0.0f;

        [unroll]
        for (int x = -1; x <= 1; ++x)
            [unroll]
            for (int y = -1; y <= 1; ++y)
                lit += current <= shadowMap.SampleLevel(gPoint, uv + float2(x, y) * k_shadowTexel, 0).r ? 1.0f : 0.0f;

        result = lit / 9.0f;
    }

    return result;
}

// Windowed inverse-square distance falloff (RTR4 §5.2.2 / Frostbite), NORMALIZED to read
// 1 at the model's distance (gSpotParams.w) so the camera headlamp keeps the model evenly
// lit at any zoom while still falling off realistically across its depth.
float distanceAttenuation(float dist)
{
    float refDist = gSpotParams.w;
    float window  = saturate(1.0f - pow(dist / max(gSpotParams.z, 1e-4f), 4.0f));

    return (refDist * refDist) / max(dist * dist, 1e-4f) * window * window;
}

// Smooth spot cone (learnopengl "Light casters"): full within the inner half-angle,
// fading to zero by the outer. gSpotDir is the axis; -L points from the light to surface.
float coneAttenuation(float3 L)
{
    float cosTheta = dot(-L, normalize(gSpotDir.xyz));

    return smoothstep(gSpotParams.y, gSpotParams.x, cosTheta);   // y cosOuter, x cosInner
}

float3 spotRadiance(float dist, float3 L)
{
    return gSpotColor.rgb * gSpotColor.a * distanceAttenuation(dist) * coneAttenuation(L);
}

// The fixed directional sun plus the camera spot light, each scaled to radiance (x PI,
// RTR4 §9.5) and modulated by a real-time PCF shadow. The sun's visibility is sampled once
// in PSMain and passed in (it also dims the ambient); the spot samples its own map here.
float3 directLighting(float3 N, float3 V, float3 worldPos, float3 albedo,
                      float metallic, float rough, float3 sunL, float sunVis)
{
    float3 sun = cookTorrance(N, V, sunL, gSunColor.rgb * gSunColor.a * AYZIT_PI, albedo, metallic, rough)
               * sunVis;

    float3 toSpot = gSpotPos.xyz - worldPos;
    float3 spotL  = normalize(toSpot);
    float3 spot   = cookTorrance(N, V, spotL, spotRadiance(length(toSpot), spotL) * AYZIT_PI, albedo, metallic, rough)
                  * shadowFactor(worldPos, N, spotL, gSpotViewProj, gCameraShadow);

    return sun + spot;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float depth = gDepth.Sample(gPoint, input.uv).r;
    if (depth >= 1.0f)
        return float4(k_background, 1.0f);   // no geometry -- the neutral background

    float4 albedoAO  = gAlbedoAO.Sample(gPoint, input.uv);
    float4 normRough = gNormalRough.Sample(gPoint, input.uv);
    float4 emisMetal = gEmissiveMetal.Sample(gPoint, input.uv);

    // Unlit: the flat base color + emissive, no lighting at all (the albedo debug view).
    if (gModeParams.x == k_shadeUnlit)
        return float4(albedoAO.rgb + emisMetal.rgb, 1.0f);

    float3 worldPos = reconstructWorld(input.uv, depth);
    float3 N = normalize(normRough.xyz);
    float3 V = normalize(gCameraPos.xyz - worldPos);

    // Lighting-only swaps in a neutral clay (mid-gray, non-metal) so only the light,
    // shadow and AO response shows -- otherwise the material's own albedo + metallic.
    bool   lightingOnly = gModeParams.x == k_shadeLightingOnly;
    float3 albedo   = lightingOnly ? float3(0.5f, 0.5f, 0.5f) : albedoAO.rgb;
    float  metallic = lightingOnly ? 0.0f : emisMetal.a;
    float  occlusion = albedoAO.a * gSsao.Sample(gPoint, input.uv).r;   // baked AO x SSAO

    // The sun's PCF visibility, sampled once and shared by the direct sun term and the
    // image-based ambient -- a sun-shadowed surface also loses the brightest part of the
    // sky, which is what keeps its shadow from reading as a flat gray fill (RTR4 §11.3.4).
    float3 sunL   = normalize(gSunDir.xyz);
    float  sunVis = shadowFactor(worldPos, N, sunL, gSunViewProj, gSunShadow);

    // The two shadowed directional lights (sun + camera), then image-based ambient
    // (learnopengl "IBL"): convolved-irradiance diffuse (dimmed by AO + the sun's shadow)
    // plus a Fresnel-weighted environment reflection (dimmed by the horizon spec-occlusion).
    float3 color = directLighting(N, V, worldPos, albedo, metallic, normRough.w, sunL, sunVis);
    color += imageBasedAmbient(N, V, sunL, albedo, metallic, normRough.w, sunVis, occlusion);
    if (!lightingOnly)
        color += emisMetal.rgb;   // emissive is not a lighting response -- omit it there

    return float4(color, 1.0f);   // linear HDR -- the resolve pass tone-maps + gamma-corrects
}
