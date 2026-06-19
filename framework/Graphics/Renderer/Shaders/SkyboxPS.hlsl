// =============================================================================
//
//  SkyboxPS.hlsl — environment skybox
//
//  A fullscreen pass that fills the background (pixels the G-buffer left empty)
//  with the environment cubemap, sampled along each pixel's world-space view ray
//  reconstructed from the inverse view-projection (learnopengl "Cubemaps"). Pixels
//  with geometry (depth < far) are discarded so the lit scene shows through. Writes
//  the linear HDR scene target; the resolve pass tone-maps it with everything else.
//
// =============================================================================

cbuffer Skybox : register(b0)
{
    float4x4 gInvViewProj;
    float4   gCameraPos;
};

TextureCube  gEnv     : register(t0);
Texture2D    gDepth   : register(t1);
SamplerState gLinear  : register(s0);   // cubemap
SamplerState gPoint   : register(s1);   // depth

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

float4 PSMain(PSInput input) : SV_TARGET
{
    if (gDepth.Sample(gPoint, input.uv).r < 1.0f)
        discard;   // geometry here -- leave the lit scene untouched

    // The view ray from two unprojected depths -- correct for perspective AND the axis
    // views' orthographic projection (parallel rays, not emanating from the eye point).
    float2 clipXY = float2(input.uv.x * 2.0f - 1.0f, 1.0f - input.uv.y * 2.0f);
    float4 nearW  = mul(float4(clipXY, 0.0f, 1.0f), gInvViewProj);
    float4 farW   = mul(float4(clipXY, 1.0f, 1.0f), gInvViewProj);
    float3 dir    = normalize(farW.xyz / farW.w - nearW.xyz / nearW.w);

    return float4(gEnv.SampleLevel(gLinear, dir, 0).rgb, 1.0f);
}
