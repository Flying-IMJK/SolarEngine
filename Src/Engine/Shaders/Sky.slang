#include "Shaders/Common.slangh"
#include "Shaders/MaterialCommon.slangh"
#include "Shaders/GBuffer.slangh"
#include "Shaders/QuadCommon.slangh"
#include "Shaders/EnvironmentCube.slangh"

struct SkyData
{
    float4x4 WVP;
    float3 ViewOffset;
    float Padding;
    GBufferData GBuffer;
};

ConstantBuffer<SkyData> data;
TextureCube SkyBoxTex;


SHADER_PROGRAM(CaptureSkyBox,
    PROGRAM_VS(VS_Quad),
    PROGRAM_PS(PS_CaptureSkyBox)
)

float4 PS_CaptureSkyBox(Quad_VS2PS input) : SV_Target0
{
    return SkyBoxTex.SampleLevel(SamplerLinearClamp, CubeFaceDirection(captureFace.Face.x, input.TexCoord), 0);
}

struct SkyInput
{
    float4 Position : SV_Position;
    float4 ScreenPos : TEXCOORD0;
};

SHADER_PROGRAM(SkyBox, PROGRAM_VS(VS), PROGRAM_PS(PS_SkyBox))

SkyInput VS(ModelInput_PosOnly input)
{
    SkyInput output;
    output.Position = mul(float4(input.Position, 1), data.WVP);
    output.ScreenPos = output.Position;
    output.Position = output.Position.xyzz;
    return output;
}

GBufferOutput PackSky(float4 color)
{
    GBufferOutput output = (GBufferOutput)0;
    output.Light = color;
    output.RT1 = float4(1, 0, 0, 0.0);
    output.RT2.a = SHADING_MODEL_UNLIT / 255.0;
    return output;
}

GBufferOutput PS_SkyBox(SkyInput input)
{
    float2 uv = (input.ScreenPos.xy / input.ScreenPos.w) * float2(0.5, -0.5) + 0.5;
    float3 position = GetViewPos(data.GBuffer, uv, LinearZ2DeviceDepth(data.GBuffer, 1));
    float3 world = mul(float4(position, 1), data.GBuffer.InvViewMatrix).xyz;
    return PackSky(SkyBoxTex.SampleLevel(SamplerLinearClamp, world - data.GBuffer.ViewPos, 0));
}
