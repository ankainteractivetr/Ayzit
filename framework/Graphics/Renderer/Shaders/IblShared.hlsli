// =============================================================================
//
//  IblShared.hlsli — shared helpers for the image-based-lighting bake
//
//  The cube-face direction mapping and the procedural sky, shared by the env-map
//  bake (and, later, the irradiance / prefilter convolutions). cubeFaceDirection
//  inverts the Direct3D cube-map face convention (D3D spec §"Cube Texture
//  Selection") so a face's pixel maps to the same world direction the hardware
//  TextureCube sampler will read back -- bake and sample stay consistent.
//
// =============================================================================

#ifndef AYZIT_IBL_SHARED_HLSLI
#define AYZIT_IBL_SHARED_HLSLI

static const float AYZIT_TAU = 6.28318530718f;

// (face, uv in [0,1] with uv.y = 0 at the top) -> normalized world direction, the
// inverse of the D3D cube selection so it matches TextureCube.Sample().
float3 cubeFaceDirection(uint face, float2 uv)
{
    float s = 2.0f * uv.x - 1.0f;
    float t = 2.0f * uv.y - 1.0f;

    float3 d;
    if (face == 0)      d = float3( 1.0f,   -t,   -s);   // +X
    else if (face == 1) d = float3(-1.0f,   -t,    s);   // -X
    else if (face == 2) d = float3(    s, 1.0f,    t);   // +Y
    else if (face == 3) d = float3(    s,-1.0f,   -t);   // -Y
    else if (face == 4) d = float3(    s,   -t, 1.0f);   // +Z
    else                d = float3(   -s,   -t,-1.0f);   // -Z

    return normalize(d);
}

// A simple analytic HDR sky: a horizon->zenith gradient over a dark ground, plus a
// bright sun disk toward the light. Linear, HDR (the sun is >1 so bloom catches it).
float3 proceduralSky(float3 dir, float3 sunDir)
{
    float3 horizon = float3(0.52f, 0.60f, 0.72f);
    float3 zenith  = float3(0.12f, 0.28f, 0.58f);
    float3 ground  = float3(0.10f, 0.09f, 0.08f);

    float3 sky = (dir.y >= 0.0f) ? lerp(horizon, zenith, pow(saturate(dir.y), 0.5f))
                                 : lerp(horizon, ground, saturate(-dir.y * 5.0f));
    float sun = pow(saturate(dot(dir, normalize(sunDir))), 350.0f);

    return sky + float3(1.0f, 0.85f, 0.6f) * sun * 12.0f;
}

#endif // AYZIT_IBL_SHARED_HLSLI
