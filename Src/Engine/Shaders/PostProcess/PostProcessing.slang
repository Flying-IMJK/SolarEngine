
// Film Grain post-process shader v1.1
// Martins Upitis (martinsh) devlog-martinsh.blogspot.com
// 2013
//
// --------------------------
// This work is licensed under a Creative Commons Attribution 3.0 Unported License.
// So you are free to share, modify and adapt it for your needs, and even use it for commercial use.
// I would also love to hear about a project you are using it.
//
// Have fun,
// Martins
// --------------------------
//
// Perlin noise shader by toneburst:
// http://machinesdontcare.wordpress.com/2009/06/25/3d-perlin-noise-sphere-vertex-shader-sourcecode/
//

#include "Shaders/Common.slangh"
#include "Shaders/Random.slangh"
#include "Shaders/PostProcess/GammaCorrectionCommon.slangh"
#include "Shaders/QuadCommon.slangh"

#ifndef USE_3D_LUT
#define USE_3D_LUT 0
#endif

struct CompositeData
{
    float3 BloomTint;
    float BloomIntensity;
    float3 VignetteTint;
    float VignetteIntensity;
    float2 DirtUVScale;
    float DirtIntensity;
    float FlareIntensity;
    float InputAspect;
    float VignetteSmoothness;
    float VignetteRoundness;
    float ChromaticIntensity;
    float ChromaticStartRadius;
    float UseLocalEV;
    float GrainAmount;
    float GrainTime;
    float2 InputSize;
    float GrainParticleSize;
    float OutputDithering;
};

ConstantBuffer<CompositeData> data;

// Film Grain
static const float permTexUnit = 1.0 / 256.0;      // Perm texture texel-size
static const float permTexUnitHalf = 0.5 / 256.0;  // Half perm texture texel-size

// Input textures
Texture2D Input0;
Texture2D<float4> AutoExposure;
Texture2D BloomLight;
Texture2D FlareLight;
Texture2D LensDirt;
Texture2D<float> LocalEV;
#if USE_3D_LUT
Texture3D ColorGradingLUT;
#else
Texture2D ColorGradingLUT;
#endif
static const float LUTSize = 32;

float3 ColorLookupTable(float3 linearColor)
{
	// Move from linear color to encoded LUT color space
	//float3 encodedColor = linearColor; // Default
	float3 encodedColor = saturate(LinearToLog(max(linearColor, 0.0) + LogToLinear(0))); // Log

	float3 uvw = encodedColor * ((LUTSize - 1) / LUTSize) + (0.5f / LUTSize);

#if USE_3D_LUT
	half3 color = ColorGradingLUT.Sample(SamplerLinearClamp, uvw).rgb;
#else
	half3 color = SampleUnwrappedTexture3D(ColorGradingLUT, SamplerLinearClamp, uvw, LUTSize).rgb;
#endif

	return color;
}

// A random texture generator
float4 rnmRGBA(in float2 tc, in float time)
{
    float noise =  sin(dot(tc + float2(time, time), float2(12.9898, 78.233))) * 43758.5453;
	float noiseR =  frac(noise) * 2.0 - 1.0;
	float noiseG =  frac(noise * 1.2154) * 2.0 - 1.0;
	float noiseB =  frac(noise * 1.3453) * 2.0 - 1.0;
	float noiseA =  frac(noise * 1.3647) * 2.0 - 1.0;
	return float4(noiseR, noiseG, noiseB, noiseA);
}

float3 rnmRGB(in float2 tc, in float time)
{
    float noise =  sin(dot(tc + float2(time, time), float2(12.9898, 78.233))) * 43758.5453;
	float noiseR =  frac(noise) * 2.0 - 1.0;
	float noiseG =  frac(noise * 1.2154) * 2.0 - 1.0;
	float noiseB =  frac(noise * 1.3453) * 2.0 - 1.0;
	return float3(noiseR, noiseG, noiseB);
}

float2 rnmRG(in float2 tc, in float time)
{
    float noise =  sin(dot(tc + float2(time, time), float2(12.9898, 78.233))) * 43758.5453;
	float noiseR =  frac(noise) * 2.0 - 1.0;
	float noiseG =  frac(noise * 1.2154) * 2.0 - 1.0;
	return float2(noiseR, noiseG);
}

float rnmA(in float2 tc, in float time)
{
    float noise =  sin(dot(tc + float2(time, time), float2(12.9898, 78.233))) * 43758.5453;
	float noiseA =  frac(noise * 1.3647) * 2.0 - 1.0;
	return noiseA;
}

float pnoise3D(in float3 p, in float time)
{
	// Integer part, scaled so +1 moves permTexUnit texel
	float3 pi = permTexUnit * floor(p) + permTexUnitHalf;
	// and offset 1/2 texel to sample texel centers. Fractional part for interpolation
	float3 pf = frac(p);

	// Noise contributions from (x=0, y=0), z=0 and z=1
	float perm00 = rnmA(pi.xy, time);
	float3  grad000 = rnmRGB(float2(perm00, pi.z), time) * 4.0 - 1.0;
	float n000 = dot(grad000, pf);
	float3  grad001 = rnmRGB(float2(perm00, pi.z + permTexUnit), time) * 4.0 - 1.0;
	float n001 = dot(grad001, pf - float3(0.0, 0.0, 1.0));

	// Noise contributions from (x=0, y=1), z=0 and z=1
	float perm01 = rnmA(pi.xy + float2(0.0, permTexUnit), time);
	float3  grad010 = rnmRGB(float2(perm01, pi.z), time) * 4.0 - 1.0;
	float n010 = dot(grad010, pf - float3(0.0, 1.0, 0.0));
	float3  grad011 = rnmRGB(float2(perm01, pi.z + permTexUnit), time) * 4.0 - 1.0;
	float n011 = dot(grad011, pf - float3(0.0, 1.0, 1.0));

	// Noise contributions from (x=1, y=0), z=0 and z=1
	float perm10 = rnmA(pi.xy + float2(permTexUnit, 0.0), time);
	float3  grad100 = rnmRGB(float2(perm10, pi.z), time) * 4.0 - 1.0;
	float n100 = dot(grad100, pf - float3(1.0, 0.0, 0.0));
	float3  grad101 = rnmRGB(float2(perm10, pi.z + permTexUnit), time) * 4.0 - 1.0;
	float n101 = dot(grad101, pf - float3(1.0, 0.0, 1.0));

	// Noise contributions from (x=1, y=1), z=0 and z=1
	float perm11 = rnmA(pi.xy + float2(permTexUnit, permTexUnit), time);
	float3  grad110 = rnmRGB(float2(perm11, pi.z), time) * 4.0 - 1.0;
	float n110 = dot(grad110, pf - float3(1.0, 1.0, 0.0));
	float3  grad111 = rnmRGB(float2(perm11, pi.z + permTexUnit), time) * 4.0 - 1.0;
	float n111 = dot(grad111, pf - float3(1.0, 1.0, 1.0));

	// Blend contributions along x
	float4 n_x = lerp(float4(n000, n001, n010, n011), float4(n100, n101, n110, n111), PerlinRamp(pf.x));

	// Blend contributions along y
	float2 n_xy = lerp(n_x.xy, n_x.zw, PerlinRamp(pf.y));

	// Blend contributions along z
	float n_xyz = lerp(n_xy.x, n_xy.y, PerlinRamp(pf.z));

	// We're done, return the final noise value
	return n_xyz;
}

float pnoise2D(in float2 p, in float time)
{
	// Integer part, scaled so +1 moves permTexUnit texel
	float2 pi = permTexUnit * floor(p) + permTexUnitHalf;
	// and offset 1/2 texel to sample texel centers. Fractional part for interpolation
	float2 pf = frac(p);

	// Noise contributions from (x=0, y=0)
	float perm00 = rnmA(pi.xy, time);
	float2 grad000 = rnmRG(float2(perm00, 0), time) * 4.0 - 1.0;
	float n000 = dot(grad000, pf);

	// Noise contributions from (x=0, y=1)
	float perm01 = rnmA(pi.xy + float2(0.0, permTexUnit), time);
	float2 grad010 = rnmRG(float2(perm01, 0), time) * 4.0 - 1.0;
	float n010 = dot(grad010, pf - float2(0.0, 1.0));

	// Noise contributions from (x=1, y=0)
	float perm10 = rnmA(pi.xy + float2(permTexUnit, 0.0), time);
	float2 grad100 = rnmRG(float2(perm10, 0), time) * 4.0 - 1.0;
	float n100 = dot(grad100, pf - float2(1.0, 0.0));

	// Noise contributions from (x=1, y=1)
	float perm11 = rnmA(pi.xy + float2(permTexUnit, permTexUnit), time);
	float2 grad110 = rnmRG(float2(perm11, 0), time) * 4.0 - 1.0;
	float n110 = dot(grad110, pf - float2(1.0, 1.0));

	// Blend contributions along x
	float2 n_x = lerp(float2(n000, n010), float2(n100, n110), PerlinRamp(pf.x));

	// Blend contributions along y
	float n_xy = lerp(n_x.x, n_x.y, PerlinRamp(pf.y));

	// We're done, return the final noise value
	return n_xy;
}

// 2d coordinate orientation thing
float2 coordRot(in float2 tc, in float angle)
{
	float rotX = ((tc.x * 2.0 - 1.0) * data.InputAspect * cos(angle)) - ((tc.y * 2.0 - 1.0) * sin(angle));
	float rotY = ((tc.y * 2.0 - 1.0) * cos(angle)) + ((tc.x * 2.0 - 1.0) * data.InputAspect * sin(angle));
	rotX = ((rotX / data.InputAspect) * 0.5 + 0.5);
	rotY = rotY * 0.5 + 0.5;
	return float2(rotX, rotY);
}


float nrand(float2 n)
{
	return frac(sin(dot(n.xy, float2(12.9898, 78.233)))* 43758.5453);
}


SHADER_PROGRAM(
    Composite,
    PROGRAM_VS(VS_Quad),
    PROGRAM_PS(PS_Composite),
    PROGRAM_MACRO(LUT_MODE, _, USE_3D_LUT)
)

float4 PS_Composite(Quad_VS2PS input) : SV_Target
{
    float2 uv = input.TexCoord;
    float2 centered = uv - 0.5;
    float2 aspect = float2(data.InputAspect, 1.0);
    float4 color = Input0.SampleLevel(SamplerLinearClamp, uv, 0);
    BRANCH
    if (data.ChromaticIntensity > 0.0)
    {
        float radius = saturate(2.0 * length(centered * aspect) / length(aspect));
        float ramp = saturate((radius - data.ChromaticStartRadius) / max(1.0 - data.ChromaticStartRadius, 1e-5));
        float2 shift = centered * (0.025 * data.ChromaticIntensity * ramp * ramp);
        color.r = Input0.SampleLevel(SamplerLinearClamp, uv + shift, 0).r;
        color.b = Input0.SampleLevel(SamplerLinearClamp, uv - shift, 0).b;
    }

    color.rgb *= AutoExposure.Load(int3(0, 0, 0)).x;
    BRANCH
    if (data.UseLocalEV > 0.0)
    {
        int2 pixel = clamp(int2(uv * data.InputSize), int2(0), int2(data.InputSize) - 1);
        color.rgb *= exp2(LocalEV.Load(int3(pixel, 0)));
    }

    // Lens buffers already contain globally exposed linear light, independent of the local EV.
    float3 lens = 0.0;
    BRANCH
    if (data.BloomIntensity > 0.0)
    {
        lens += BloomLight.SampleLevel(SamplerLinearClamp, uv, 0).rgb * data.BloomTint * data.BloomIntensity;
    }
    
    BRANCH
    if (data.FlareIntensity > 0.0)
    {
        lens += FlareLight.SampleLevel(SamplerLinearClamp, uv, 0).rgb * data.FlareIntensity;
    }
    
    BRANCH
    if (data.DirtIntensity > 0.0)
    {
        lens *= 1.0 + saturate(LensDirt.SampleLevel(SamplerLinearClamp, centered * data.DirtUVScale + 0.5, 0).rgb) * data.DirtIntensity;
    }
    color.rgb += lens;

    if (data.VignetteIntensity > 0.0)
    {
        float2 edge = abs(centered) * 2.0;
        float circularRadius = length(edge * aspect) / min(data.InputAspect, 1.0);
        float radius = lerp(max(edge.x, edge.y), circularRadius, data.VignetteRoundness);
        float mask = smoothstep(1.0 - data.VignetteSmoothness, 1.0, radius);
        color.rgb = lerp(color.rgb, data.VignetteTint, mask * data.VignetteIntensity);
    }

	// Existing procedural approximation, not UE's grain-texture algorithm. Keep its modulation
	// in scene-linear HDR and separate from quantization dithering after output encoding.
	if (data.GrainAmount > 0)
	{
		float2 rotCoords = coordRot(uv, data.GrainTime);
		float noise = pnoise2D(rotCoords * (data.InputSize / data.GrainParticleSize), data.GrainTime);
		color.rgb *= max(0.0, 1.0 + noise * data.GrainAmount);
	}

	// The combined LUT includes the complete legacy LDR-LUT round trip, linear fade,
	// and the final SDR sRGB transfer function. It is required even with ToneMapping None.
	color.rgb = ColorLookupTable(color.rgb);

	// Output quantization dithering belongs here, in device-encoded space. Disabled until
	// an output-precision policy is connected; it must not be used as HDR film grain.
	if (data.OutputDithering > 0)
	{
		color.rgb += (nrand(input.TexCoord + frac(data.GrainTime)) - 0.5) * data.OutputDithering;
	}
	color.rgb = saturate(color.rgb);

	// Return final pixel color (preserve input alpha)
	return color;
}
