// =============================================================================
//
//  TonemapResolvePS.hlsl — HDR resolve: tone-map + gamma + FXAA
//
//  The final fullscreen pass. It reads the linear HDR scene, maps it to display
//  range with the ACES filmic curve (Narkowicz fit), gamma-corrects to sRGB, and
//  runs FXAA as the custom anti-aliasing resolve -- the edge-aware luma blend from
//  Timothy Lottes' FXAA (learnopengl "Anti Aliasing", RTR4 §5.4.2). FXAA works on
//  the tone-mapped perceptual image, so every neighbor tap is tone-mapped + gamma-
//  corrected on the fly (sampleLdr), avoiding a separate LDR target. Writes the LDR
//  ring slot, leaving it in RENDER_TARGET for the D3D11On12 compositor.
//
// =============================================================================

cbuffer Resolve : register(b0)
{
    float4 gParams;   // xy = 1/viewport (texel size), z = exposure, w = bloom intensity
};

Texture2D    gHdr    : register(t0);
Texture2D    gBloom  : register(t1);
SamplerState gLinear : register(s0);

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

static const float k_fxaaSpanMax   = 8.0f;
static const float k_fxaaReduceMul = 1.0f / 8.0f;
static const float k_fxaaReduceMin = 1.0f / 128.0f;

// ACES filmic tone-map (Krzysztof Narkowicz approximation).
float3 acesFilmic(float3 x)
{
    const float a = 2.51f, b = 0.03f, c = 2.43f, d = 0.59f, e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

// The display-space color at 'uv': (scene + bloom) x exposure -> ACES -> sRGB gamma.
float3 sampleLdr(float2 uv)
{
    float3 scene = gHdr.Sample(gLinear, uv).rgb;
    float3 bloom = gBloom.Sample(gLinear, uv).rgb * gParams.w;

    return pow(acesFilmic((scene + bloom) * gParams.z), 1.0f / 2.2f);
}

float luma(float3 color)
{
    return dot(color, float3(0.299f, 0.587f, 0.114f));
}

// The sub-pixel offset along the detected edge, from the four corner lumas.
float2 fxaaDirection(float lNW, float lNE, float lSW, float lSE, float2 texel)
{
    float2 dir = float2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));

    float reduce  = max((lNW + lNE + lSW + lSE) * 0.25f * k_fxaaReduceMul, k_fxaaReduceMin);
    float rcpMin  = 1.0f / (min(abs(dir.x), abs(dir.y)) + reduce);

    return clamp(dir * rcpMin, -k_fxaaSpanMax, k_fxaaSpanMax) * texel;
}

float3 fxaa(float2 uv, float2 texel)
{
    float lNW = luma(sampleLdr(uv + float2(-texel.x, -texel.y)));
    float lNE = luma(sampleLdr(uv + float2( texel.x, -texel.y)));
    float lSW = luma(sampleLdr(uv + float2(-texel.x,  texel.y)));
    float lSE = luma(sampleLdr(uv + float2( texel.x,  texel.y)));
    float3 mid = sampleLdr(uv);
    float  lM  = luma(mid);

    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));

    float2 dir   = fxaaDirection(lNW, lNE, lSW, lSE, texel);
    float3 inner = 0.5f * (sampleLdr(uv + dir * (1.0f / 3.0f - 0.5f)) + sampleLdr(uv + dir * (2.0f / 3.0f - 0.5f)));
    float3 outer = inner * 0.5f + 0.25f * (sampleLdr(uv + dir * -0.5f) + sampleLdr(uv + dir * 0.5f));

    return (luma(outer) < lMin || luma(outer) > lMax) ? inner : outer;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    return float4(fxaa(input.uv, gParams.xy), 1.0f);
}
