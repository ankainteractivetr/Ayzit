// =============================================================================
//
//  BloomBlurPS.hlsl — separable Gaussian blur
//
//  One axis of a two-pass Gaussian (learnopengl "Bloom"): the host runs it once
//  horizontally then once vertically (and may repeat) to widen the glow cheaply.
//  Nine taps, five unique weights, sampled with a linear-clamp sampler.
//
// =============================================================================

cbuffer Bloom : register(b0)
{
    float4 gParams;   // xy = 1/viewport texel size, zw = blur direction (1,0) or (0,1)
};

Texture2D    gSource : register(t0);
SamplerState gLinear : register(s0);

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

static const float k_weight[5] = {0.227027f, 0.1945946f, 0.1216216f, 0.054054f, 0.016216f};

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 step   = gParams.xy * gParams.zw;
    float3 result = gSource.Sample(gLinear, input.uv).rgb * k_weight[0];

    [unroll]
    for (int i = 1; i < 5; ++i) {
        float2 offset = step * i;
        result += gSource.Sample(gLinear, input.uv + offset).rgb * k_weight[i];
        result += gSource.Sample(gLinear, input.uv - offset).rgb * k_weight[i];
    }

    return float4(result, 1.0f);
}
