
#include <Runtime/Resource/Importers/CreateMaterial.h>

#include <Runtime/Core/Serialization/MemoryWriteStream.h>
#include <Runtime/Core/Thread/Threading.h>

#include <Runtime/Render/Assets/Material/MaterialShader.h>
#include <Runtime/Resource/Assets/Materials/Generator/MaterialGenerator.h>
#include <Runtime/Resource/Assets/Materials/Generator/MaterialLayer.h>
#include <Runtime/Resource/Assets/Materials/Material.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
#define SET_POS(node, pos) meta.Position = pos; node->Meta.AddEntry(11, (byte*)&meta, sizeof(meta));
#define CONNECT(boxA, boxB) boxA.Connections.Add(&boxB); boxB.Connections.Add(&boxA)

    namespace
    {
        template<typename T>
        ShaderGraphNode<>* AddValueNode(MaterialLayer* layer, const float& value, const float& defaultValue)
        {
            if (Math::IsNearEqual(value, defaultValue))
                return nullptr;
            auto& node = layer->Graph.Nodes.AddOne();
            node.ID = layer->Graph.Nodes.Count();
            node.Type = GRAPH_NODE_MAKE_TYPE(2, 3);
            node.Boxes.Resize(1);
            node.Boxes[0] = MaterialGraphBox(&node, 0, VariantTypes::Float); // Value
            node.Values.Resize(1);
            node.Values[0] = value;
            return &node;
        }

        template<typename T>
        ShaderGraphNode<>* AddValueNode(MaterialLayer* layer, const Color& value, const Color& defaultValue)
        {
            if (value == defaultValue)
                return nullptr;
            auto& node = layer->Graph.Nodes.AddOne();
            node.ID = layer->Graph.Nodes.Count();
            node.Type = GRAPH_NODE_MAKE_TYPE(2, 7);
            node.Boxes.Resize(5);
            node.Boxes[0] = MaterialGraphBox(&node, 0, VariantTypes::Float4); // Color
            node.Boxes[1] = MaterialGraphBox(&node, 1, VariantTypes::Float); // R
            node.Boxes[2] = MaterialGraphBox(&node, 2, VariantTypes::Float); // G
            node.Boxes[3] = MaterialGraphBox(&node, 3, VariantTypes::Float); // B
            node.Boxes[4] = MaterialGraphBox(&node, 4, VariantTypes::Float); // A
            node.Values.Resize(1);
            node.Values[0] = value;
            return &node;
        }

        ShaderGraphNode<>* AddMultiplyNode(MaterialLayer* layer)
        {
            auto& node = layer->Graph.Nodes.AddOne();
            node.ID = layer->Graph.Nodes.Count();
            node.Type = GRAPH_NODE_MAKE_TYPE(3, 3);
            node.Boxes.Resize(3);
            node.Boxes[0] = MaterialGraphBox(&node, 0, VariantTypes::Float4); // A
            node.Boxes[1] = MaterialGraphBox(&node, 1, VariantTypes::Float4); // B
            node.Boxes[2] = MaterialGraphBox(&node, 2, VariantTypes::Float4); // Result
            node.Values.Resize(2);
            node.Values[0] = 1.0f;
            node.Values[1] = 1.0f;
            return &node;
        }

        ShaderGraphNode<>* AddTextureNode(MaterialLayer* layer, const UID& textureId, bool normalMap = false)
        {
            if (!textureId.IsValid())
                return nullptr;
            auto& node = layer->Graph.Nodes.AddOne();
            node.ID = layer->Graph.Nodes.Count();
            node.Type = GRAPH_NODE_MAKE_TYPE(5, normalMap ? 4 : 1);
            node.Boxes.Resize(7);
            node.Boxes[0] = MaterialGraphBox(&node, 0, VariantTypes::Float2); // UVs
            node.Boxes[6] = MaterialGraphBox(&node, 6, VariantTypes::Object); // Texture Reference
            node.Boxes[1] = MaterialGraphBox(&node, 1, VariantTypes::Float4); // Color
            node.Boxes[2] = MaterialGraphBox(&node, 2, VariantTypes::Float); // R
            node.Boxes[3] = MaterialGraphBox(&node, 3, VariantTypes::Float); // G
            node.Boxes[4] = MaterialGraphBox(&node, 4, VariantTypes::Float); // B
            node.Boxes[5] = MaterialGraphBox(&node, 5, VariantTypes::Float); // A
            node.Values.Resize(1);
            node.Values[0] = textureId;
            return &node;
        }

        struct Meta11 // TypeID: 11, for nodes
        {
            Float2 Position;
            bool Selected;
        };

        template<typename T>
        void AddInput(MaterialLayer* layer, Meta11 meta, MaterialGraphBoxes box, const UID& texture, const T& value, const T& defaultValue, const Float2& pos, ShaderGraphNode<>** outTextureNode = nullptr)
        {
            auto textureNode = AddTextureNode(layer, texture);
            auto valueNode = AddValueNode<T>(layer, value, defaultValue);
            if (textureNode && valueNode)
            {
                auto diffuseMultiply = AddMultiplyNode(layer);
                CONNECT(diffuseMultiply->Boxes[0], textureNode->Boxes[1]);
                CONNECT(diffuseMultiply->Boxes[1], valueNode->Boxes[0]);
                CONNECT(layer->Root->Boxes[static_cast<int32>(box)], diffuseMultiply->Boxes[2]);
                SET_POS(valueNode, pos + Float2(-467.7404, 91.41332));
                SET_POS(textureNode, pos + Float2(-538.096, -103.9724));
                SET_POS(diffuseMultiply, pos + Float2(-293.5272f, -2.926111f));
            }
            else if (textureNode)
            {
                CONNECT(layer->Root->Boxes[static_cast<int32>(box)], textureNode->Boxes[1]);
                SET_POS(textureNode, pos + Float2(-293.5272f, -2.926111f));
            }
            else if (valueNode)
            {
                CONNECT(layer->Root->Boxes[static_cast<int32>(box)], valueNode->Boxes[0]);
                SET_POS(valueNode, pos + Float2(-293.5272f, -2.926111f));
            }
            if (outTextureNode)
                *outTextureNode = textureNode;
        }
    }

    MaterialOptions::MaterialOptions()
    {
        Info.Domain = MaterialDomain::Surface;
        Info.BlendMode = MaterialBlendMode::Opaque;
        Info.ShadingModel = MaterialShadingModel::Lit;
        Info.UsageFlags = MaterialUsage::None;
        Info.FeaturesFlags = MaterialFeatures::None;
        Info.DecalBlendingMode = MaterialDecalBlendingMode::Translucent;
        Info.TransparentLightingMode = MaterialTransparentLightingMode::Surface;
        // Info.PostFxLocation = MaterialPostFxLocation::AfterPostProcessingPass;
        Info.CullMode = CullMode::Normal;
        Info.MaskThreshold = 0.3f;
        Info.OpacityThreshold = 0.12f;
        Info.TessellationMode = TessellationMethod::None;
        Info.MaxTessellationFactor = 15;
    }

    CreateAssetResult CreateMaterial::Create(CreateAssetContext& context)
    {
        // Base
        IMPORT_SETUP(Material, ShaderStorage::Header::Version);
        context.SkipMetadata = true;

        if (!context.CustomArg)
        {
            LOG_ERROR("Resource", "Material creation requires explicit source MaterialOptions.");
            return CreateAssetResult::Error;
        }
        const MaterialOptions& materialOptions = *static_cast<const MaterialOptions*>(context.CustomArg);
        ShaderStorage::Header shaderHeader;
        Platform::MemoryClear(&shaderHeader, sizeof(shaderHeader));
        shaderHeader.Material.Info   = materialOptions.Info;

        if (materialOptions.ShaderID.IsValid())
        {
            shaderHeader.Material.GraphVersion = -1;
            shaderHeader.Material.ShaderID     = materialOptions.ShaderID;

            Shader* shader = AssetContent::LoadAsync<Shader>(materialOptions.ShaderID);
            if (!shader || !shader->WaitForLoaded())
            {
                LOG_ERROR("Resource", "Cannot load the Shader used to create a material.");
                return CreateAssetResult::Error;
            }

            Threading::ScopeLock shaderLock(shader->Locker);
            if (!IShaderAsset::IsNullRenderer())
            {
                MaterialShader* material = MaterialShader::Create(shader->GetGPUShader(), materialOptions.Info);
                if (!material)
                {
                    return CreateAssetResult::Error;
                }
                Delete(material);
            }

            context.Data.CustomData.Copy(&shaderHeader);
            MaterialParams parameters;
            parameters.SyncShaderParameters(shader->GetMaterialParameters());
            MemoryWriteStream parameterStream(256);
            parameters.Save(&parameterStream);
            if (!context.AllocateChunk(SHADER_FILE_CHUNK_MATERIAL_PARAMS))
            {
                return CreateAssetResult::CannotAllocateChunk;
            }
            context.Data.Header.Chunks[SHADER_FILE_CHUNK_MATERIAL_PARAMS]->Data.Copy(parameterStream.GetHandle(), parameterStream.GetPosition());
        }
        else
        {
            shaderHeader.Material.GraphVersion = MATERIAL_GRAPH_VERSION;
            {
                // Graph source and its initial authoring values are fixed by the creation MaterialOptions.

                // Generate Visject Surface with custom material properties setup
                auto layer = MaterialLayer::CreateDefault(context.Data.Header.ID);
                if (!context.AllocateChunk(SHADER_FILE_CHUNK_VISJECT_SURFACE))
                {
                    return CreateAssetResult::CannotAllocateChunk;
                }
                layer->Graph.Nodes.EnsureCapacity(32);
                layer->Root = &layer->Graph.Nodes[0];
                for (auto& box : layer->Root->Boxes)
                    box.Parent = layer->Root;
                Meta11 meta;
                meta.Selected = false;

                // Diffuse + Mask
                ShaderGraphNode<>* diffuseTextureNode;
                AddInput(layer, meta, MaterialGraphBoxes::Color, materialOptions.Diffuse.Texture, materialOptions.Diffuse.Color, Colors::Black, Float2::Zero, &diffuseTextureNode);
                if (diffuseTextureNode && materialOptions.Diffuse.HasAlphaMask)
                {
                    CONNECT(layer->Root->Boxes[static_cast<int32>(MaterialGraphBoxes::Mask)], diffuseTextureNode->Boxes[5]);
                }

                // Emissive
                AddInput(layer, meta, MaterialGraphBoxes::Emissive, materialOptions.Emissive.Texture, materialOptions.Emissive.Color, Colors::Black, Float2(0, 200));

                // Opacity
                AddInput(layer, meta, MaterialGraphBoxes::Opacity, materialOptions.Opacity.Texture, materialOptions.Opacity.Value, 1.0f, Float2(0, 400));

                // Opacity
                AddInput(layer, meta, MaterialGraphBoxes::Roughness, materialOptions.Roughness.Texture, materialOptions.Roughness.Value, 0.5f, Float2(200, 400));

                // Normal
                auto normalMap = AddTextureNode(layer, materialOptions.Normals.Texture, true);
                if (normalMap)
                {
                    CONNECT(layer->Root->Boxes[static_cast<int32>(MaterialGraphBoxes::Normal)], normalMap->Boxes[1]);
                    SET_POS(normalMap, Float2(-893.5272f, -200.926111f));
                }

                MemoryWriteStream stream(512);
                layer->Graph.Save(&stream, true);
                context.Data.Header.Chunks[SHADER_FILE_CHUNK_VISJECT_SURFACE]->Data.Copy(stream.GetHandle(), stream.GetPosition());
                Delete(layer);
            }
            context.Data.CustomData.Copy(&shaderHeader);
        }

        return CreateAssetResult::Ok;
    }
} // namespace SE
