// =============================================================================
//
//  SsaoPS.hlsl — screen-space ambient occlusion
//
//  Estimates how much ambient light each pixel is shadowed from by nearby geometry
//  (learnopengl "SSAO", RTR4 §11.3.5). It reconstructs the pixel's world position
//  from depth, builds a TBN basis from the G-buffer normal and a tiled noise
//  rotation, then samples a hemisphere of kernel points: a point counts as occluded
//  when the depth buffer shows nearer geometry along its screen ray. The sampling
//  radius scales with distance to the camera, so it stays consistent across models
//  of any size (the viewer auto-frames, so camera distance tracks model scale).
//
// =============================================================================

cbuffer Ssao : register(b0)
{
    float4x4 gViewProj;
    float4x4 gInvViewProj;
    float4   gCameraPos;
    float4   gParams;       // x = radius factor, y = bias, z = power, w = kernel size
    float4   gNoiseScale;   // xy = viewport / noise size (tiles the rotation noise)
    float4   gKernel[32];   // hemisphere offsets in tangent space
};

Texture2D    gDepth       : register(t0);
Texture2D    gNormalRough : register(t1);
Texture2D    gNoise       : register(t2);
SamplerState gPoint       : register(s0);   // point-clamp (depth + normal)
SamplerState gNoiseWrap   : register(s1);   // point-wrap (noise)

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

float3 reconstructWorld(float2 uv, float depth)
{
    float4 ndc   = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f);
    float4 world = mul(ndc, gInvViewProj);

    return world.xyz / world.w;
}

// The world position the depth buffer holds at 'uv' (the actual surface there). Uses an
// explicit LOD (no mips) so the sample carries no gradient -- it is read inside the
// varying-length kernel loop, where a gradient instruction would force an unroll.
float3 sceneWorldAt(float2 uv)
{
    return reconstructWorld(uv, gDepth.SampleLevel(gPoint, uv, 0).r);
}

// The TBN basis that orients the kernel: the surface normal, randomly rotated about
// it by the tiled noise so neighboring pixels sample different directions.
float3x3 kernelBasis(float2 uv, float3 N)
{
    float3 rnd = gNoise.SampleLevel(gNoiseWrap, uv * gNoiseScale.xy, 0).xyz * 2.0f - 1.0f;
    float3 T   = normalize(rnd - N * dot(rnd, N));

    return float3x3(T, cross(N, T), N);
}

float occlusionFor(float3 P, float3 samplePos, float radius)
{
    float4 clip   = mul(float4(samplePos, 1.0f), gViewProj);
    float2 sUv    = clip.xy / clip.w * float2(0.5f, -0.5f) + 0.5f;
    float3 sceneP = sceneWorldAt(sUv);

    float sampleDist = length(gCameraPos.xyz - samplePos);
    float sceneDist  = length(gCameraPos.xyz - sceneP);
    float range      = smoothstep(0.0f, 1.0f, radius / max(abs(sampleDist - sceneDist), 1e-4f));

    // Bias is a fraction of the radius, not an absolute world distance: the radius already
    // tracks camera distance, so this keeps SSAO scale-invariant. An absolute bias caused
    // acne/halos on large models and washed AO away entirely on sub-unit ones.
    return (sceneDist < sampleDist - gParams.y * radius) ? range : 0.0f;
}

float PSMain(PSInput input) : SV_TARGET
{
    float depth = gDepth.SampleLevel(gPoint, input.uv, 0).r;
    if (depth >= 1.0f)
        return 1.0f;   // background -- fully lit

    float3 P = reconstructWorld(input.uv, depth);
    float3 N = normalize(gNormalRough.SampleLevel(gPoint, input.uv, 0).xyz);
    float3x3 tbn = kernelBasis(input.uv, N);
    float radius = gParams.x * length(gCameraPos.xyz - P);

    float occlusion = 0.0f;
    int   count = (int)gParams.w;
    for (int i = 0; i < count; ++i)
        occlusion += occlusionFor(P, P + mul(gKernel[i].xyz, tbn) * radius, radius);

    return pow(saturate(1.0f - occlusion / count), gParams.z);
}
