#pragma once

#include <Runtime/Render/RenderEnum.h>

namespace SE
{
    class GPUBuffer;
    class IMaterial;
    class Ocean;
    struct RenderContext;

    // Immutable grid and index ranges shared by all ocean views.
    class OceanClipmap
    {
    public:
        void Draw(RenderContext& context, IMaterial* material, const Ocean& ocean);
        void Release();

    private:
        struct Grid
        {
            GPUBuffer* Positions  = nullptr;
            GPUBuffer* Attributes = nullptr;
            GPUBuffer* Indices    = nullptr;

            template<typename Index>
            bool Init(int32 cells);
            void Release();
        };

        Grid m_Grids[4];
    };
} // namespace SE
