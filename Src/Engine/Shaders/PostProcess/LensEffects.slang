// Bloom pyramid and image-based aperture scatter for lens reflections.
struct FilterData
{
    float2 TexelSize;
    float Threshold;
    float SoftKnee;
    float Scatter;
    float Padding;
    int2 OutputSize;
};

struct BokehData
{
    float2 TexelSize;
    float KernelSize;
    float Threshold;
    int2 InputSize;
    float InverseArea;
    int UseShape;
};

struct FlareData
{
    float4 Tint;
    float4 Tints[8];
};

ConstantBuffer<BokehData> bokehData;
ConstantBuffer<FlareData> flareData;
Texture2D BokehShape;
ConstantBuffer<FilterData> filterData;
Texture2D Input0;
Texture2D<float4> AutoExposure;
Texture2D FineLevel;
RWTexture2D<float4> FilterOutput;
SamplerState LensSampler;

SHADER_PROGRAM(Threshold, PROGRAM_CS(CS_Threshold))
SHADER_PROGRAM(Downsample, PROGRAM_CS(CS_Downsample))
SHADER_PROGRAM(Upsample, PROGRAM_CS(CS_Upsample))
SHADER_PROGRAM(Bokeh, PROGRAM_VS(VS_Bokeh), PROGRAM_PS(PS_Bokeh))
SHADER_PROGRAM(Reflections, PROGRAM_VS(VS_Reflections), PROGRAM_PS(PS_Reflections))

float3 ExtractHighlight(int2 pixel, float exposure)
{
    float3 color = max(Input0.Load(int3(pixel, 0)).rgb, 0.0) * exposure;
    float luminance = dot(color, float3(0.2126, 0.7152, 0.0722));
    if (any(isnan(color)) || any(isinf(color)) || !(luminance > 0.0) || isinf(luminance))
        return 0.0;

    float excess = luminance - filterData.Threshold;
    float knee = filterData.SoftKnee;
    float soft = clamp(excess + knee, 0.0, 2.0 * knee);
    soft *= soft / max(4.0 * knee, 1e-6);
    return color * saturate(max(excess, soft) / luminance);
}

[numthreads(8, 8, 1)]
void CS_Threshold(uint3 id : SV_DispatchThreadID)
{
    if (any(int2(id.xy) >= filterData.OutputSize))
        return;
    // Integrate the source footprint in texel space before filtering. On odd dimensions
    // adjacent output pixels share the boundary texel instead of duplicating the last row.
    uint width, height;
    Input0.GetDimensions(width, height);
    int2 size = int2(width, height);
    int2 dst = int2(id.xy);
    int2 targetSize = filterData.OutputSize;
    float2 start = float2(dst * size) / targetSize;
    float2 end = float2((dst + 1) * size) / targetSize;
    int2 first = int2(floor(start));
    int2 limit = min(int2(ceil(end)), size);
    float scale = AutoExposure.Load(int3(0, 0, 0)).x;
    float2 extent = end - start;
    float3 sum = 0.0;
    for (int y = first.y; y < limit.y; ++y)
    {
        for (int x = first.x; x < limit.x; ++x)
        {
            float2 cell = float2(x, y);
            float2 coverage = (min(end, cell + 1.0) - max(start, cell)) / extent;
            sum += ExtractHighlight(int2(x, y), scale) * (coverage.x * coverage.y);
        }
    }
    FilterOutput[id.xy] = float4(sum, 1.0);
}

float3 FilterLevel(float2 uv, float2 stepUV)
{
    // Normalized tent over bilinear taps for the shared highlight pyramid.
    float3 result = Input0.SampleLevel(LensSampler, uv, 0).rgb * 0.5;
    result += Input0.SampleLevel(LensSampler, uv + stepUV, 0).rgb * 0.125;
    result += Input0.SampleLevel(LensSampler, uv - stepUV, 0).rgb * 0.125;
    result += Input0.SampleLevel(LensSampler, uv + float2(stepUV.x, -stepUV.y), 0).rgb * 0.125;
    result += Input0.SampleLevel(LensSampler, uv + float2(-stepUV.x, stepUV.y), 0).rgb * 0.125;
    return result;
}

[numthreads(8, 8, 1)]
void CS_Downsample(uint3 id : SV_DispatchThreadID)
{
    if (any(int2(id.xy) >= filterData.OutputSize))
        return;
    float2 uv = (float2(id.xy) + 0.5) / filterData.OutputSize;
    FilterOutput[id.xy] = float4(FilterLevel(uv, filterData.TexelSize), 1.0);
}

[numthreads(8, 8, 1)]
void CS_Upsample(uint3 id : SV_DispatchThreadID)
{
    if (any(int2(id.xy) >= filterData.OutputSize))
        return;
    float2 uv = (float2(id.xy) + 0.5) / filterData.OutputSize;
    float3 coarse = FilterLevel(uv, filterData.TexelSize);
    float3 fine = FineLevel.SampleLevel(LensSampler, uv, 0).rgb;
    FilterOutput[id.xy] = float4(lerp(fine, coarse, filterData.Scatter), 1.0);
}

struct FlareVertex
{
    float4 Position : SV_Position;
    noperspective float2 UV : TEXCOORD0;
    noperspective float3 Light : TEXCOORD1;
    noperspective float2 Screen : TEXCOORD2;
};

float2 QuadCorner(uint vertexID)
{
    // Two triangles sharing the diagonal between the top right and bottom left.
    return float2(float(vertexID & 1u), vertexID >= 2u && vertexID < 5u ? 1.0 : 0.0);
}

float DiscMask(float2 screen)
{
    float weight = saturate(1.0 - dot(screen, screen));
    return weight * weight;
}

FlareVertex VS_Bokeh(uint vertexID : SV_VertexID, uint instanceID : SV_InstanceID)
{
    uint width = uint(bokehData.InputSize.x);
    float2 uv = float2(instanceID % width, instanceID / width) * bokehData.TexelSize;
    // A 2x guard band leaves space for the aperture at the edge of the source image.
    float2 sourcePos = uv - 0.5;
    float3 light = Input0.SampleLevel(LensSampler, uv, 0).rgb * DiscMask(sourcePos);
    float brightness = light.r + light.g + light.b;
    float size = brightness >= bokehData.Threshold ? bokehData.KernelSize : 0.0;

    FlareVertex output;
    output.UV = QuadCorner(vertexID);
    output.Screen = sourcePos + (output.UV * 2.0 - 1.0) * size * bokehData.TexelSize;
    output.Position = float4(output.Screen * float2(1.0, -1.0), 0.0, 1.0);
    output.Light = light * bokehData.InverseArea;
    return output;
}

float4 PS_Bokeh(FlareVertex input) : SV_Target0
{
    float3 aperture;
    if (bokehData.UseShape != 0)
        aperture = BokehShape.SampleLevel(LensSampler, input.UV, 0).rgb;
    else
        aperture = 1.0 - smoothstep(0.8, 1.0, length(input.UV * 2.0 - 1.0));
    return float4(input.Light * aperture, 0.0);
}

FlareVertex VS_Reflections(uint vertexID : SV_VertexID, uint instanceID : SV_InstanceID)
{
    float4 tint = flareData.Tints[instanceID];
    // Seven intervals between eight reflections, expanded to undo the 2x guard band.
    // A negative scale mirrors the image through the optical center.
    float scale = (tint.a - 0.5) * 7.0 * 2.0;
    FlareVertex output;
    output.UV = QuadCorner(vertexID);
    output.Screen = (output.UV * 2.0 - 1.0) * scale;
    output.Position = float4(output.Screen * float2(1.0, -1.0), 0.0, 1.0);
    output.Light = flareData.Tint.rgb * tint.rgb;
    return output;
}

float4 PS_Reflections(FlareVertex input) : SV_Target0
{
    float edge = DiscMask(input.Screen) * DiscMask(input.Screen * 0.8);
    float3 bokeh = Input0.SampleLevel(LensSampler, input.UV, 0).rgb;
    return float4(bokeh * input.Light * edge, 0.0);
}
