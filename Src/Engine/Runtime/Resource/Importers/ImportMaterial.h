#pragma once

#include <Runtime/Resource/Importers/Types.h>

namespace SE
{
    /// Imports a complete material source file as a Material asset.
    class ImportMaterial
    {
    public:
        static CreateAssetResult Import(CreateAssetContext& context);
    };
} // namespace SE
