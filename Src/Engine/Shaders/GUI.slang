
#include "Shaders/Common.slangh"
#include "Shaders/GUICommon.slangh"


#ifndef BLUR_V
#define BLUR_V 0
#endif

#define MAX_SAMPLES 64

struct Data
{
	float4x4 ViewProjection;
}


struct BlurData
{
    float2 InvBufferSize;
    uint SampleCount;
    float Dummy0;
    float4 Bounds;
    float4 WeightAndOffsets[MAX_SAMPLES / 2];
};

struct PreviewData
{
    int MipLevel;
    int ChannelMask;
    int PointSampling;
    int Padding;
};

ParameterBlock<PreviewData> previewData;
ParameterBlock<Data> data;
ParameterBlock<BlurData> blurData;
Texture2D ImageTex;
TextureCube CubeTex;

SHADER_PROGRAM(Image,
	PROGRAM_VS(VS),
	PROGRAM_PS(PS_Image)
)

SHADER_PROGRAM(ImagePoint,
	PROGRAM_VS(VS),
	PROGRAM_PS(PS_ImagePoint)
)

SHADER_PROGRAM(CubeImage,
	PROGRAM_VS(VS),
	PROGRAM_PS(PS_CubeImage)
)

SHADER_PROGRAM(TexturePreview,
    PROGRAM_VS(VS),
    PROGRAM_PS(PS_TexturePreview)
)

SHADER_PROGRAM(CubeTexturePreview,
    PROGRAM_VS(VS),
    PROGRAM_PS(PS_CubeTexturePreview)
)

SHADER_PROGRAM(Color, 
	PROGRAM_VS(VS),
	PROGRAM_PS(PS_Color)
)

SHADER_PROGRAM(LineAA, 
	PROGRAM_VS(VS),
	PROGRAM_PS(PS_LineAA)
)

SHADER_PROGRAM(Font, 
	PROGRAM_VS(VS),
	PROGRAM_PS(PS_Font)
)

SHADER_PROGRAM(Downscale, 
	PROGRAM_VS(VS_Quad),
	PROGRAM_PS(PS_Downscale)
)

SHADER_PROGRAM(Blur, 
	PROGRAM_VS(VS_Quad),
	PROGRAM_PS(PS_Blur),
	PROGRAM_MACRO(BLUR_DIRECTION, _, BLUR_V)
)



VS2PS VS(Render2DVertex input)
{
	VS2PS output;
	
	// Render2D::RenderingFeatures::VertexSnapping
	if ((int)input.CustomDataAndClipOrigin.y & 1)
		input.Position = (float2)(int2)input.Position;

    output.Position = mul(float4(input.Position, 0, 1), data.ViewProjection);
	output.Color = input.Color;
	output.TexCoord = input.TexCoord;
	output.ClipOriginAndPos = float4(input.CustomDataAndClipOrigin.zw, input.Position);
	output.ClipExtents = input.ClipExtents;
	output.CustomData = input.CustomDataAndClipOrigin.xy;

	return output;
}

float4 PS_Image(VS2PS input) : SV_Target0
{
	PerformClipping(input);

	return ImageTex.Sample(SamplerLinearClamp, input.TexCoord) * input.Color;
}


float4 PS_ImagePoint(VS2PS input) : SV_Target0
{
	PerformClipping(input);

    return ImageTex.Sample(SamplerPointClamp, input.TexCoord) * input.Color;
}


float3 CubePreviewDirection(float2 uv, out float coverage)
{
    float2 position = uv * float2(2.0, -2.0) + float2(-1.0, 1.0);
	float radiusSquared = dot(position, position);
	float radius = sqrt(radiusSquared);
	coverage = saturate((1.0 - radius) / max(fwidth(radius), 0.0001));

	// Reconstruct the visible hemisphere and reflect a fixed camera ray into the cube map.
	float3 normal = float3(position, sqrt(saturate(1.0 - radiusSquared)));
	return reflect(float3(0.0, 0.0, -1.0), normal);
}

float4 PS_CubeImage(VS2PS input) : SV_Target0
{
    PerformClipping(input);
    float coverage;
    float3 direction = CubePreviewDirection(input.TexCoord, coverage);
	float3 color = CubeTex.Sample(SamplerLinearClamp, direction).rgb * input.Color.rgb;
	return float4(color, coverage * input.Color.a);
}

float4 PreviewChannels(float4 texel)
{
    int mask = previewData.ChannelMask;
    if (mask == 1 || mask == 2 || mask == 4 || mask == 8)
    {
        float value = mask == 1 ? texel.r : mask == 2 ? texel.g : mask == 4 ? texel.b : texel.a;
        return float4(value.xxx, 1.0);
    }

    return float4((mask & 1) ? texel.r : 0.0, (mask & 2) ? texel.g : 0.0,
                  (mask & 4) ? texel.b : 0.0, (mask & 8) ? texel.a : 1.0);
}

float4 PS_TexturePreview(VS2PS input) : SV_Target0
{
    PerformClipping(input);
    int mip = previewData.MipLevel;
    bool point = previewData.PointSampling != 0;
    float4 texel;
    if (mip < 0)
        texel = point ? ImageTex.Sample(SamplerPointClamp, input.TexCoord) : ImageTex.Sample(SamplerLinearClamp, input.TexCoord);
    else
        texel = point ? ImageTex.SampleLevel(SamplerPointClamp, input.TexCoord, mip) : ImageTex.SampleLevel(SamplerLinearClamp, input.TexCoord, mip);
    return PreviewChannels(texel) * input.Color;
}

float4 PS_CubeTexturePreview(VS2PS input) : SV_Target0
{
    PerformClipping(input);
    float coverage;
    float3 direction = CubePreviewDirection(input.TexCoord, coverage);
    int mip = previewData.MipLevel;
    bool point = previewData.PointSampling != 0;
    float4 texel;
    if (mip < 0)
        texel = point ? CubeTex.Sample(SamplerPointClamp, direction) : CubeTex.Sample(SamplerLinearClamp, direction);
    else
        texel = point ? CubeTex.SampleLevel(SamplerPointClamp, direction, mip) : CubeTex.SampleLevel(SamplerLinearClamp, direction, mip);
    float4 color = PreviewChannels(texel) * input.Color;
    color.a *= coverage;
    return color;
}

float4 PS_Color(VS2PS input) : SV_Target0
{
	PerformClipping(input);

	return input.Color;
}

float4 PS_LineAA(VS2PS input) : SV_Target0
{
	PerformClipping(input);

	float lineWidth = input.CustomData.x; // Set per-vertex
	float filterWidthScale = 1; // Must match C++ code
	float gradient = input.TexCoord.x;
	float2 gradientDerivative = float2(abs(ddx(gradient)), abs(ddy(gradient)));
	float pixelSizeInUV = sqrt(dot(gradientDerivative, gradientDerivative));
	float halfLineWidthUV = 0.5f * pixelSizeInUV * lineWidth;
	float halfFilterWidthUV = filterWidthScale * pixelSizeInUV;
	float distanceToLineCenter = abs(0.5f - gradient);
	float lineCoverage = smoothstep(halfLineWidthUV + halfFilterWidthUV, halfLineWidthUV - halfFilterWidthUV, distanceToLineCenter);
	if (lineCoverage <= 0.0f)
		discard;
	input.Color.a *= lineCoverage;

	return input.Color;
}

float4 PS_Font(VS2PS input) : SV_Target0
{
	PerformClipping(input);

	float4 color = input.Color;
	color.a *= ImageTex.Sample(SamplerLinearClamp, input.TexCoord).r;
	return color;
}

float4 GetSample(float weight, float offset, float2 uv)
{
#if BLUR_V
    const float2 uvOffset = float2(offset * blurData.InvBufferSize.x, 0);
#else
    const float2 uvOffset = float2(0, offset * blurData.InvBufferSize.y);
#endif

	return ImageTex.Sample(SamplerLinearClamp, uv + uvOffset) * weight
	     + ImageTex.Sample(SamplerLinearClamp, uv - uvOffset) * weight;
}

// 1:-1 to 0:1
float2 ClipToUv(float2 clipPos)
{
	return clipPos * float2(0.5, -0.5) + float2(0.5, 0.5);
}

float4 PS_Downscale(Quad_VS2PS input) : SV_Target0
{
    float2 boundsPos = input.TexCoord * blurData.Bounds.zw + blurData.Bounds.xy;

	float4 clipPos = mul(float4(boundsPos, 0, 1), data.ViewProjection);
	clipPos.xy /= clipPos.w;

	float2 uvPos = ClipToUv(clipPos.xy);

	// TODO: use 4-tap box blur to reduce aliasing when downscaling

	return ImageTex.Sample(SamplerLinearClamp, uvPos);
}

float4 PS_Blur(Quad_VS2PS input) : SV_Target0
{
    float2 uv = input.TexCoord;
    float4 result = ImageTex.Sample(SamplerLinearClamp, uv) * blurData.WeightAndOffsets[0].x;

    {
        float weight = blurData.WeightAndOffsets[0].z;
        float offset = blurData.WeightAndOffsets[0].w;
		result += GetSample(weight, offset, uv);
	}

    for (uint i = 2; i < blurData.SampleCount; i += 2)
	{
		uint index = i / 2;
        {
            float weight = blurData.WeightAndOffsets[index].x;
            float offset = blurData.WeightAndOffsets[index].y;
			result += GetSample(weight, offset, uv);
		}

        {
            float weight = blurData.WeightAndOffsets[index].z;
            float offset = blurData.WeightAndOffsets[index].w;
			result += GetSample(weight, offset, uv);
		}
	}

	return float4(result.rgb, 1);
}
