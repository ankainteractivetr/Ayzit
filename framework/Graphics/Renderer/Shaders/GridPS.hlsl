// =============================================================================
//
//  GridPS.hlsl — infinite ground grid + shadow catcher
//
//  A fullscreen pass (after the skybox) that draws an Unreal-style ground grid the
//  model sits on. Each pixel's view ray is intersected with the world plane y=groundY
//  (RTR4 §22 ray-plane); pixels whose scene depth is nearer than the hit are skipped,
//  so the model occludes the floor. Anti-aliased grid lines come from screen-space
//  derivatives (fwidth, "the AA grid"), and the directional shadow map is sampled at
//  the floor point so the model casts a soft gray shadow onto it (learnopengl "Shadow
//  Mapping"). The result is a TRANSLUCENT floor alpha-blended over the HDR scene that
//  fades toward the horizon -- the fade distance is sized (OGridPass k_fadeFactor) so the
//  grid stays visible across the free camera's fly range, not just a few radii out.
//
// =============================================================================

cbuffer Grid : register(b0)
{
    float4x4 gInvViewProj;
    float4x4 gSunViewProj;     // world -> sun clip (orthographic), the floor's sun shadow
    float4x4 gCameraViewProj;  // world -> spot clip (perspective), the floor's spot shadow
    float4   gSpotPos;         // xyz = camera/spot position, w = spot intensity
    float4   gSunDir;          // xyz = sun direction, w = sun intensity
    float4   gGridParams;      // x groundY, y cellSize, z fadeDistance, w majorEvery
};

Texture2D    gDepth        : register(t0);
Texture2D    gCameraShadow : register(t1);
Texture2D    gSunShadow    : register(t2);
SamplerState gPoint        : register(s0);

static const float  k_shadowTexel  = 1.0f / 2048.0f;            // matches the shadow map size
static const float3 k_groundColor  = float3(0.50f, 0.51f, 0.54f); // linear; tone-maps to a light gray
static const float3 k_lineColor    = float3(0.72f, 0.74f, 0.78f); // brighter than the ground
static const float3 k_shadowColor  = float3(0.040f, 0.045f, 0.060f); // cool sky-lit cast matte (B>R), backdrop-independent
static const float  k_groundOpacity = 0.16f;                    // faint floor tint over the sky -- the see-through look
static const float  k_shadowOpacity = 0.98f;                    // near-opaque so the matte keeps its darkness over any backdrop

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

// World position from the screen uv + sampled depth, unprojected (the deferred recipe).
float3 reconstructWorld(float2 uv, float depth)
{
    float4 ndc   = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f);
    float4 world = mul(ndc, gInvViewProj);

    return world.xyz / world.w;
}

// One anti-aliased grid intensity at world xz for a given cell size: 1 on a line, 0
// between, with fwidth giving a constant ~1px line width at any distance/zoom.
float gridIntensity(float2 xz, float cell)
{
    float2 coord = xz / cell;
    float2 deriv = max(fwidth(coord), 1e-5f);
    float2 g     = abs(frac(coord - 0.5f) - 0.5f) / deriv;

    return 1.0f - min(min(g.x, g.y), 1.0f);
}

// Minor cells plus brighter major lines every gGridParams.w cells.
float gridLine(float2 xz)
{
    float minor = gridIntensity(xz, gGridParams.y);
    float major = gridIntensity(xz, gGridParams.y * gGridParams.w);

    return max(minor * 0.5f, major);
}

// One light's floor visibility: 3x3 PCF of its shadow map at the floor point (N is the
// plane's up). 1 = lit, down toward 0 in full shadow; outside that frustum stays lit.
float floorShadowOne(float3 worldPos, float4x4 lightViewProj, Texture2D shadowMap)
{
    float4 clip = mul(float4(worldPos, 1.0f), lightViewProj);
    float3 ndc  = clip.xyz / clip.w;
    float2 uv   = ndc.xy * float2(0.5f, -0.5f) + 0.5f;

    // clip.w > 0 first: the spot's PERSPECTIVE projection gives w < 0 for floor behind the
    // eye, which flips ndc and would pass a bogus in-frustum test. (Ortho sun w is 1.)
    float result = 1.0f;   // outside the light frustum stays lit
    if (clip.w > 0.0f && all(uv >= 0.0f) && all(uv <= 1.0f) && ndc.z <= 1.0f) {
        float current = ndc.z - 0.0015f;
        float lit     = 0.0f;

        [unroll]
        for (int x = -1; x <= 1; ++x)
            [unroll]
            for (int y = -1; y <= 1; ++y)
                lit += current <= shadowMap.SampleLevel(gPoint, uv + float2(x, y) * k_shadowTexel, 0).r ? 1.0f : 0.0f;

        result = lit / 9.0f;
    }

    return result;
}

// Shadow catcher: a floor point is shadowed where EITHER light is occluded, so the two PCF
// visibilities MULTIPLY (independent occluders, RTR4 §11.4) -- the world-fixed sun and the
// camera spot each cast an equally deep, readable cast shadow, neither washing the other.
float floorShadow(float3 worldPos)
{
    float sunVis  = floorShadowOne(worldPos, gSunViewProj, gSunShadow);
    float spotVis = floorShadowOne(worldPos, gCameraViewProj, gCameraShadow);

    return sunVis * spotVis;
}

// Parametric distance along a unit ray (origin + dir*t) to the plane y = groundY, or a
// negative value when the ray runs parallel to / away from it so the caller discards.
float planeHitDistance(float originY, float dirY)
{
    float t = -1.0f;
    if (abs(dirY) >= 1e-4f)
        t = (gGridParams.x - originY) / dirY;

    return t;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    // The view ray from two unprojected depths -- correct for BOTH perspective and the
    // axis views' orthographic projection (where rays are parallel, not eye-centered).
    float3 nearP = reconstructWorld(input.uv, 0.0f);
    float3 dir   = normalize(reconstructWorld(input.uv, 1.0f) - nearP);

    float t = planeHitDistance(nearP.y, dir.y);
    if (t <= 0.0f)
        discard;   // ray points away from the floor (above the horizon)

    float depth = gDepth.Sample(gPoint, input.uv).r;
    if (depth < 1.0f && length(reconstructWorld(input.uv, depth) - nearP) < t)
        discard;   // the model is in front of the floor here

    float3 hit       = nearP + dir * t;
    float  lineAlpha = gridLine(hit.xz);
    float  fade      = saturate(1.0f - t / gGridParams.z);
    float  shadow    = floorShadow(hit);

    // Translucent shadow-catcher (the look the user prefers): a faint ground tint that
    // lets the backdrop show through where lit, and a near-opaque DARK matte where shadowed
    // so the cast shadow keeps its darkness over any backdrop (RTR4 shadow matte). 'fade'
    // tapers the whole floor toward the horizon; gGridParams.z (see OGridPass k_fadeFactor)
    // is set generously so it stays visible across the fly range, not just a few radii out.
    float3 litTone = lerp(k_groundColor, k_lineColor, lineAlpha);
    float3 color   = lerp(k_shadowColor, litTone, shadow);
    float  body    = max(k_groundOpacity, (1.0f - shadow) * k_shadowOpacity);
    float  alpha   = fade * max(lineAlpha, body);

    return float4(color, alpha);
}
