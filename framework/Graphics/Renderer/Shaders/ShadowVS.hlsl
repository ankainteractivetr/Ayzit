// =============================================================================
//
//  ShadowVS.hlsl — shadow-map depth vertex stage
//
//  Renders the model's depth from the light's point of view (learnopengl "Shadow
//  Mapping", RTR4 §7.4). It reuses the G-buffer's skinning + per-object world from
//  the shared surface; the Frame cbuffer's matrix (b0) holds the light view-
//  projection for this pass, so the same skinned world position is projected into
//  light space. Depth-only -- there is no pixel stage.
//
// =============================================================================

#include "GBufferShared.hlsli"

struct ShadowOutput
{
    float4 clip : SV_POSITION;
};

ShadowOutput VSMain(VSInput input)
{
    float3 localPos, localNrm, localTan, localBitan;
    applySkin(input, localPos, localNrm, localTan, localBitan);

    float4 worldPos = mul(float4(localPos, 1.0f), gWorld);

    ShadowOutput output;
    output.clip = mul(worldPos, gViewProj);   // gViewProj (b0) holds the light view-projection here
    return output;
}
