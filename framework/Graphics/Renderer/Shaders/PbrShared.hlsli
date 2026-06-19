// =============================================================================
//
//  PbrShared.hlsli — Cook-Torrance physically based BRDF
//
//  The microfacet specular + Lambertian diffuse model from learnopengl "PBR /
//  Theory" and RTR4 §9: GGX/Trowbridge-Reitz normal distribution, Smith
//  geometry with Schlick-GGX, and the Schlick Fresnel. Shared by the deferred
//  lighting pass (direct lights) and, later, the image-based lighting terms.
//  Linear-space throughout; tone-mapping + gamma happen in the resolve pass.
//
// =============================================================================

#ifndef AYZIT_PBR_SHARED_HLSLI
#define AYZIT_PBR_SHARED_HLSLI

static const float AYZIT_PI = 3.14159265359f;

// GGX/Trowbridge-Reitz: the fraction of microfacets aligned with the half vector.
float distributionGGX(float3 N, float3 H, float roughness)
{
    float a      = roughness * roughness;
    float a2     = a * a;
    float nDotH  = max(dot(N, H), 0.0f);
    float denom  = nDotH * nDotH * (a2 - 1.0f) + 1.0f;

    return a2 / max(AYZIT_PI * denom * denom, 1e-7f);
}

float geometrySchlickGGX(float nDotX, float roughness)
{
    float r = roughness + 1.0f;
    float k = (r * r) / 8.0f;   // direct-lighting remap

    return nDotX / (nDotX * (1.0f - k) + k);
}

// Smith: self-shadowing + masking of the microfacets, both view and light sides.
float geometrySmith(float3 N, float3 V, float3 L, float roughness)
{
    float ggxV = geometrySchlickGGX(max(dot(N, V), 0.0f), roughness);
    float ggxL = geometrySchlickGGX(max(dot(N, L), 0.0f), roughness);

    return ggxV * ggxL;
}

float3 fresnelSchlick(float cosTheta, float3 f0)
{
    return f0 + (1.0f - f0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

// Fresnel with a roughness term (learnopengl "IBL Specular"): rough surfaces keep less
// grazing reflectance, so the ambient specular does not over-brighten silhouettes.
float3 fresnelSchlickRoughness(float cosTheta, float3 f0, float roughness)
{
    float3 ceiling = max(float3(1.0f - roughness, 1.0f - roughness, 1.0f - roughness), f0);
    return f0 + (ceiling - f0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

// The base reflectance: 0.04 for dielectrics, the albedo for metals.
float3 reflectanceAt(float3 albedo, float metallic)
{
    return lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);
}

// One light's outgoing radiance toward the eye (Cook-Torrance). 'L' points toward the
// light, 'radiance' is its color x intensity (already attenuated for a point light).
float3 cookTorrance(float3 N, float3 V, float3 L, float3 radiance,
                    float3 albedo, float metallic, float roughness)
{
    float3 H  = normalize(V + L);
    float3 f0 = reflectanceAt(albedo, metallic);

    float  ndf = distributionGGX(N, H, roughness);
    float  g   = geometrySmith(N, V, L, roughness);
    float3 f   = fresnelSchlick(max(dot(H, V), 0.0f), f0);

    float3 numerator   = ndf * g * f;
    float  denominator = 4.0f * max(dot(N, V), 0.0f) * max(dot(N, L), 0.0f) + 1e-4f;
    float3 specular    = numerator / denominator;

    float3 kd = (1.0f - f) * (1.0f - metallic);
    float  nDotL = max(dot(N, L), 0.0f);

    return (kd * albedo / AYZIT_PI + specular) * radiance * nDotL;
}

#endif // AYZIT_PBR_SHARED_HLSLI
