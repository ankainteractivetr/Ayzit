// =============================================================================
//
//  BloomBrightPS.hlsl — bloom bright-pass
//
//  Extracts the HDR scene's bright highlights (the part above the threshold) for the
//  blur chain to spread into a glow (learnopengl "Bloom"). A soft knee keeps the
//  contribution continuous around the threshold instead of a hard cut.
//
// =============================================================================

cbuffer Bloom : register(b0)
{
    float4 gParams;   // x = threshold
};

Texture2D    gScene  : register(t0);
SamplerState gLinear : register(s0);

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

float4 PSMain(PSInput input) : SV_TARGET
{
    float3 color = gScene.Sample(gLinear, input.uv).rgb;

    float brightness   = max(color.r, max(color.g, color.b));
    float contribution = max(brightness - gParams.x, 0.0f) / max(brightness, 1e-4f);

    return float4(color * contribution, 1.0f);
}
