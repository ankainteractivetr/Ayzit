// =============================================================================
//
//  IblIrradiancePS.hlsl — diffuse irradiance convolution (one face per draw)
//
//  Convolves the environment cubemap into an irradiance map: for the face pixel's
//  world direction (the surface normal), integrate incoming radiance over the
//  hemisphere around it, cosine-weighted (learnopengl "Diffuse irradiance",
//  RTR4 §10.5). The lighting pass samples the result for the diffuse ambient term.
//
// =============================================================================

#include "IblShared.hlsli"

cbuffer Convolve : register(b0)
{
    float4 gParams;   // x = cube face index
};

TextureCube  gEnv     : register(t0);
SamplerState gLinear  : register(s0);

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

static const uint k_phiSamples   = 180;
static const uint k_thetaSamples = 45;

// An orthonormal basis around the normal, so hemisphere samples can be oriented to it.
void basisFor(float3 n, out float3 right, out float3 up)
{
    float3 reference = abs(n.y) < 0.999f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
    right = normalize(cross(reference, n));
    up    = cross(n, right);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float3 normal = cubeFaceDirection((uint)gParams.x, input.uv);
    float3 right, up;
    basisFor(normal, right, up);

    float3 irradiance = float3(0.0f, 0.0f, 0.0f);
    float  samples    = 0.0f;

    [loop]
    for (uint p = 0; p < k_phiSamples; ++p) {
        float phi = AYZIT_TAU * (float)p / k_phiSamples;
        [loop]
        for (uint t = 0; t < k_thetaSamples; ++t) {
            float theta = (0.5f * AYZIT_TAU * 0.5f) * (float)t / k_thetaSamples;   // 0..PI/2
            float3 tangent = float3(sin(theta) * cos(phi), sin(theta) * sin(phi), cos(theta));
            float3 dir = tangent.x * right + tangent.y * up + tangent.z * normal;

            irradiance += gEnv.SampleLevel(gLinear, dir, 0).rgb * cos(theta) * sin(theta);
            samples += 1.0f;
        }
    }

    return float4(3.14159265359f * irradiance / samples, 1.0f);
}
