#pragma once

#include "Runtime/Render/Assets/Material/IMaterial.h"
#include "Runtime/Render/Assets/Material/MaterialParams.h"

#include <Runtime/Resource/BinaryAsset.h>
#include <Runtime/ShaderCompilation/ShaderCompileTypes.h>

namespace SE
{
    class MaterialInstance;
    class MaterialShader;

    SE_CLASS(Reflect, API(NoSpawn, Abstract))
    class SE_API_RUNTIME MaterialBase : public BinaryAsset, public IMaterial
    {
        SE_DEFINE_CLASS(MaterialBase, BinaryAsset);
        ASSET_HEADER(MaterialBase);

    protected:
        // Effective selections in shader declaration order, including inherited values.
        ShaderVariants m_Variants;

    public:
        /// <summary>
        /// The material parameters collection.
        /// </summary>
        MaterialParams Params;

    public:

        /// <summary>
        /// Event called when parameters collections gets modified.
        /// </summary>
        Action ParamsChanged;

        /// Propagates selection changes independently of the parameter layout.
        Action VariantsChanged;

        /// <summary>
        /// Returns true if material is an material instance.
        /// </summary>
        SE_FUNCTION(API())
        virtual bool IsMaterialInstance() const = 0;

        /// <summary>
        /// Queries renderer readiness without waiting. Referenced texture residency is checked separately.
        /// </summary>
        SE_FUNCTION(API())
        virtual bool IsReady() const override = 0;

        SE_FUNCTION(API())
        virtual bool IsGraphShader() const = 0;

        /// <summary>
        /// Gets the material info, structure which describes material surface.
        /// </summary>
        SE_FUNCTION(API())
        FORCE_INLINE const MaterialInfo& Info() const
        {
            return GetInfo();
        }

    public:
        /// Borrowed selections. Reacquire after a variant change or reload.
        const ShaderVariants& GetVariants() const { return m_Variants; }

        SE_FUNCTION(API())
        virtual String GetVariantSelection(const StringView& group) const = 0;
        SE_FUNCTION(API())
        virtual bool SetVariantSelection(const StringView& group, const StringView& member) = 0;

        virtual List<ShaderMacroGroup>& GetVariantGroups() = 0;
        
        SE_FUNCTION(API())
        FORCE_INLINE List<ShaderMacroGroup>& VariantGroups()
        {
            return GetVariantGroups();
        };
        
        /// <summary>
        /// Gets the material parameters collection.
        /// </summary>
        SE_FUNCTION(API())
        const List<MaterialParameter>& GetParameters() const
        {
            return Params;
        }

        /// <summary>
        /// Gets the parameter count of a loaded material. Query on the thread that owns material edits.
        /// </summary>
        SE_FUNCTION(API())
        int32 GetParametersCount() const
        {
            return Params.Count();
        }

        /// <summary>
        /// Gets a borrowed parameter from a loaded material, or null for an invalid index.
        /// Query and use it on the thread that owns material edits; reacquire it after parameter rebuilds. /// </summary>
        SE_FUNCTION(API())
        MaterialParameter* GetParameter(int32 parameterIndex);

        /// <summary>Gets a borrowed parameter by parameter ID (not object ID), or null if missing or unloaded. Same lifetime as the indexed query.</summary>
        SE_FUNCTION(API())
        MaterialParameter* GetParameter(const UID& parameterId);

        /// <summary>
        /// Gets a borrowed parameter by display name, or null if missing or unloaded.
        /// Query and use it on the thread that owns material edits; reacquire it after parameter rebuilds.
        /// </summary>
        SE_FUNCTION(API())
        MaterialParameter* GetParameter(const StringView& name);

        /// <summary>
        /// Gets the material parameter value.
        /// </summary>
        /// <returns>The parameter value.</returns>
        Variant GetParameterValue(const StringView& name);

        /// <summary>
        /// Sets the material parameter value (and sets GetIsOverride to true).
        /// </summary>
        /// <param name="name">The parameter name.</param>
        /// <param name="value">The value to set.</param>
        /// <param name="warnIfMissing">True if warn if parameter is missing, otherwise will do nothing.</param>
        void SetParameterValue(const StringView& name, const Variant& value, bool warnIfMissing = true);

        /// <summary>
        /// Creates the virtual material instance of this material which allows to override any material parameters.
        /// </summary>
        /// <returns>The created virtual material instance asset.</returns>
        MaterialInstance* CreateVirtualInstance();

        uint32 GetSerializedVersion() const override;

    public:
        // [BinaryAsset]
#if SE_EDITOR
        void GetReferences(List<UID>& output) const override
        {
            // Base
            BinaryAsset::GetReferences(output);

            Params.GetReferences(output);
        }
#endif
    };
} // SE
