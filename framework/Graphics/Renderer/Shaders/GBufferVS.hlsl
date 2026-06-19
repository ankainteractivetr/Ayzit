// =============================================================================
//
//  GBufferVS.hlsl — deferred geometry vertex stage
//
//  Skins the vertex (or passes a rigid one through), places it with the per-object
//  world transform and projects it, carrying the world-space position and tangent
//  basis to the pixel stage for the G-buffer fill.
//
// =============================================================================

#include "GBufferShared.hlsli"

PSInput VSMain(VSInput input)
{
    PSInput output;

    float3 localPos, localNrm, localTan, localBitan;
    applySkin(input, localPos, localNrm, localTan, localBitan);
    localPos = applyDisplacement(localPos, localNrm, input.uv);

    float4 worldPos = mul(float4(localPos, 1.0f), gWorld);

    output.worldPos   = worldPos.xyz;
    output.clip       = mul(worldPos, gViewProj);
    output.worldNrm   = mul(float4(localNrm, 0.0f), gWorldInvTrans).xyz;
    output.worldTan   = mul(float4(localTan, 0.0f), gWorld).xyz;
    output.worldBitan = mul(float4(localBitan, 0.0f), gWorld).xyz;
    output.uv         = input.uv;
    output.color      = input.color;

    return output;
}
