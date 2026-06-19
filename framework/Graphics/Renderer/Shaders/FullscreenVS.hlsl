// =============================================================================
//
//  FullscreenVS.hlsl — fullscreen-triangle vertex stage
//
//  Emits one oversized triangle that covers the screen from the vertex id alone
//  (no vertex/index buffer): the standard SV_VertexID trick (learnopengl
//  "Deferred Shading", RTR4 §3.8). Every fullscreen pass -- lighting, SSAO,
//  bloom, tone-map -- draws three vertices with this. uv is 0..1 across the
//  surface; the clip y is flipped so uv.y = 0 is the top.
//
// =============================================================================

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

VSOutput VSMain(uint id : SV_VertexID)
{
    VSOutput output;

    output.uv       = float2((id << 1) & 2, id & 2);
    output.position = float4(output.uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);

    return output;
}
