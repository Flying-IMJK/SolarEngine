#ifndef SE_ENVIRONMENT_CUBE
#define SE_ENVIRONMENT_CUBE

struct CaptureFaceData { uint4 Face; };
ConstantBuffer<CaptureFaceData> captureFace;

// Cube sampler face order (+X,-X,+Y,-Y,+Z,-Z); texture V increases downwards.
float3 CubeFaceDirection(uint face, float2 uv)
{
    float2 p = 2.0 * uv - 1.0;
    switch (face)
    {
    case 0: return normalize(float3(1, -p.y, -p.x));
    case 1: return normalize(float3(-1, -p.y, p.x));
    case 2: return normalize(float3(p.x, 1, p.y));
    case 3: return normalize(float3(p.x, -1, -p.y));
    case 4: return normalize(float3(p.x, -p.y, 1));
    default: return normalize(float3(-p.x, -p.y, -1));
    }
}
#endif
