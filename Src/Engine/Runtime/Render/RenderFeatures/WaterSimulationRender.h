#pragma once

#include <Runtime/Core/Math/Vector4.h>
#include <Runtime/Resource/AssetRef.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    class GPUContext;
    class GPUSampler;
    class GPUTexture;
    class WaterSimulation;

    // One active provider per scene. Render-thread updates publish textures for all views of the frame.
    class WaterSimulationRender
    {
    public:
        ~WaterSimulationRender();
        void Release();
        void Update(GPUContext* pContext, const WaterSimulation& settings);
        static void Bind(ShaderProgramInstance* pProgram, const WaterSimulation* pProvider);

    private:
        enum Program
        {
            InitializeSpectrum,
            EvolveSpectrum,
            TransformRows,
            TransformColumns,
            BuildMips,
            ProgramCount
        };

        struct Band
        {
            GPUTexture* Initial = nullptr;
            GPUTexture* Displacement = nullptr;
            GPUTexture* Derivatives = nullptr;
            GPUTexture* SlopeMoment = nullptr;
        };

        bool SetupResources();
        void OnShaderReloading(Asset* pAsset);
        bool AllocateTexture(GPUTexture*& texture, const Char* name, PixelFormat format, bool mipChain = false);

        AssetRef<Shader> m_Shader;
        ShaderProgramInstance* m_Programs[ProgramCount] = {};
        GPUSampler* m_Sampler = nullptr;
        GPUTexture* m_Work[4] = {};
        Band m_Bands[3];
        Float4 m_Wind = Float4::Zero;
        Float4 m_Amplitude = Float4::Zero;
        Float4 m_Choppiness = Float4::Zero;
        float m_Spread = 0;
        uint32 m_Seed = 0;
        double m_Time = 0;
        uint64 m_Frame = ~uint64(0);
        uint32 m_Initialized = 0;
        uint32 m_Published = 0;
    };
} // namespace SE
