// =============================================================================
//
//  IblSkyPS.hlsl — environment cubemap bake (one face per draw)
//
//  A fullscreen pass run once per cube face: it maps the face's pixel to a world
//  direction and evaluates the procedural sky, filling the environment cubemap the
//  skybox samples and the IBL convolutions integrate (learnopengl "Diffuse
//  irradiance"). HDR output -- the sun stays above 1.0 for bloom + tone-mapping.
//
// =============================================================================

#include "IblShared.hlsli"

cbuffer SkyBake : register(b0)
{
    float4 gParams;   // x = cube face index, yzw = sun direction (toward the light)
};

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

float4 PSMain(PSInput input) : SV_TARGET
{
    float3 dir = cubeFaceDirection((uint)gParams.x, input.uv);
    return float4(proceduralSky(dir, gParams.yzw), 1.0f);
}
