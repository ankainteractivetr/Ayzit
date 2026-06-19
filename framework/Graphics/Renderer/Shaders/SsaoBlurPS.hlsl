// =============================================================================
//
//  SsaoBlurPS.hlsl — SSAO blur
//
//  A 4x4 box blur over the raw SSAO, which removes the tiling pattern left by the
//  4x4 rotation noise (learnopengl "SSAO"). Single channel in, single channel out.
//
// =============================================================================

cbuffer Blur : register(b0)
{
    float4 gTexel;   // xy = 1/viewport
};

Texture2D    gSsao  : register(t0);
SamplerState gPoint : register(s0);

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

float PSMain(PSInput input) : SV_TARGET
{
    float sum = 0.0f;

    [unroll]
    for (int x = -2; x < 2; ++x)
        [unroll]
        for (int y = -2; y < 2; ++y)
            sum += gSsao.Sample(gPoint, input.uv + float2(x, y) * gTexel.xy).r;

    return sum / 16.0f;
}
