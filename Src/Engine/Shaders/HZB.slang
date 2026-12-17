SHADER_PROGRAM(Build1, PROGRAM_CS(CS_Build1))
SHADER_PROGRAM(Build2, PROGRAM_CS(CS_Build2))
SHADER_PROGRAM(Build3, PROGRAM_CS(CS_Build3))
SHADER_PROGRAM(Build4, PROGRAM_CS(CS_Build4))

Texture2D<float> InputDepth;
RWTexture2D<float> Output0;
RWTexture2D<float> Output1;
RWTexture2D<float> Output2;
RWTexture2D<float> Output3;

groupshared float Tile[8][8];

// Each dispatch binds a single input mip. Extend the last real texel into the padding.
void ReduceDepth(uint2 pixel, uint2 lane)
{
    uint width, height;
    InputDepth.GetDimensions(width, height);
    uint2 edge = uint2(width, height) - 1;
    uint2 p = pixel * 2;
    float a = InputDepth.Load(int3(min(p, edge), 0));
    float b = InputDepth.Load(int3(min(p + uint2(1, 0), edge), 0));
    float c = InputDepth.Load(int3(min(p + uint2(0, 1), edge), 0));
    float d = InputDepth.Load(int3(min(p + uint2(1, 1), edge), 0));
    float furthest = max(max(a, b), max(c, d));
    Tile[lane.y][lane.x] = furthest;

    Output0.GetDimensions(width, height);
    if (all(pixel < uint2(width, height)))
        Output0[pixel] = furthest;
}

// One lane owns each disjoint square and replaces its top-left sample.
// Inactive lanes still participate in every group barrier.
void ReduceTile(uint2 pixel, uint2 lane, uint stride, RWTexture2D<float> outputMip)
{
    GroupMemoryBarrierWithGroupSync();
    uint size = 2 * stride;
    if (all((lane & (size - 1)) == 0))
    {
        float a = Tile[lane.y][lane.x];
        float b = Tile[lane.y][lane.x + stride];
        float c = Tile[lane.y + stride][lane.x];
        float d = Tile[lane.y + stride][lane.x + stride];
        float furthest = max(max(a, b), max(c, d));
        Tile[lane.y][lane.x] = furthest;

        uint width, height;
        outputMip.GetDimensions(width, height);
        uint2 dst = pixel / size;
        if (all(dst < uint2(width, height)))
            outputMip[dst] = furthest;
    }
}

[numthreads(8, 8, 1)]
void CS_Build1(uint3 pixel : SV_DispatchThreadID, uint3 lane : SV_GroupThreadID)
{
    ReduceDepth(pixel.xy, lane.xy);
}

[numthreads(8, 8, 1)]
void CS_Build2(uint3 pixel : SV_DispatchThreadID, uint3 lane : SV_GroupThreadID)
{
    ReduceDepth(pixel.xy, lane.xy);
    ReduceTile(pixel.xy, lane.xy, 1, Output1);
}

[numthreads(8, 8, 1)]
void CS_Build3(uint3 pixel : SV_DispatchThreadID, uint3 lane : SV_GroupThreadID)
{
    ReduceDepth(pixel.xy, lane.xy);
    ReduceTile(pixel.xy, lane.xy, 1, Output1);
    ReduceTile(pixel.xy, lane.xy, 2, Output2);
}

[numthreads(8, 8, 1)]
void CS_Build4(uint3 pixel : SV_DispatchThreadID, uint3 lane : SV_GroupThreadID)
{
    ReduceDepth(pixel.xy, lane.xy);
    ReduceTile(pixel.xy, lane.xy, 1, Output1);
    ReduceTile(pixel.xy, lane.xy, 2, Output2);
    ReduceTile(pixel.xy, lane.xy, 4, Output3);
}
