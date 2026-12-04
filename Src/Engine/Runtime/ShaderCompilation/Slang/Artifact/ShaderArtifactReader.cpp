#include "ShaderArtifactReader.h"

#include "Runtime/Core/Encoding.h"
#include "Runtime/Core/Serialization/Json.h"

namespace SE
{
	namespace
	{
		bool RequireMember(const Json::Value& object, const char* name, Json::Value::ConstMemberIterator& member, String& error)
		{
			if (!object.IsObject())
			{
				error = SE_TEXT("ShaderArtifact node is not an object.");
				return false;
			}
			member = object.FindMember(name);
			if (member == object.MemberEnd())
			{
				error = String(SE_TEXT("ShaderArtifact missing field: ")) + StringAnsi(name).ToString();
				return false;
			}
			return true;
		}

		bool ReadString(const Json::Value& object, const char* name, String& value, String& error)
		{
			Json::Value::ConstMemberIterator member;
			if (!RequireMember(object, name, member, error) || !member->value.IsString())
			{
				if (error.IsEmpty())
				{
					error = String::Format(SE_TEXT("ShaderArtifact field must be string: {0}"), StringAnsiView(name));
				}
				return false;
			}
            value = member->value.GetText();
			return true;
		}

		bool ReadString(const Json::Value& object, const char* name, StringAnsi& value, String& error)
        {
            Json::Value::ConstMemberIterator member;
            if (!RequireMember(object, name, member, error) || !member->value.IsString())
            {
                if (error.IsEmpty())
                {
                    error = String(SE_TEXT("ShaderArtifact field must be string: ")) + StringAnsi(name).ToString();
                }
                return false;
            }
            value = StringAnsi(member->value.GetString(), static_cast<int32>(member->value.GetStringLength()));
            return true;
        }

		bool ReadUint(const Json::Value& object, const char* name, uint32& value, String& error)
		{
			Json::Value::ConstMemberIterator member;
			if (!RequireMember(object, name, member, error) || !member->value.IsUint())
			{
				if (error.IsEmpty())
				{
					error = String(SE_TEXT("ShaderArtifact field must be uint: ")) + StringAnsi(name).ToString();
				}
				return false;
			}
			value = member->value.GetUint();
			return true;
		}

		bool ReadArray(const Json::Value& object, const char* name, const Json::Value*& value, String& error)
		{
			Json::Value::ConstMemberIterator member;
			if (!RequireMember(object, name, member, error) || !member->value.IsArray())
			{
				if (error.IsEmpty())
				{
					error = String(SE_TEXT("ShaderArtifact field must be array: ")) + StringAnsi(name).ToString();
				}
				return false;
			}
			value = &member->value;
			return true;
		}

		// Reader 顶点输入边界同时区分“显式空数组”和“字段缺失”，禁止为旧缓存补默认值。
		namespace VertexInputReader
		{
			const char* ShaderTypeName(const VertexInputType type)
			{
				switch (type)
				{
				case VertexInputType::Float: return "float";
				case VertexInputType::Float2: return "float2";
				case VertexInputType::Float3: return "float3";
				case VertexInputType::Float4: return "float4";
				case VertexInputType::Int: return "int";
				case VertexInputType::Int2: return "int2";
				case VertexInputType::Int3: return "int3";
				case VertexInputType::Int4: return "int4";
				case VertexInputType::UInt: return "uint";
				case VertexInputType::UInt2: return "uint2";
				case VertexInputType::UInt3: return "uint3";
				case VertexInputType::UInt4: return "uint4";
				case VertexInputType::Half: return "half";
				case VertexInputType::Half2: return "half2";
				case VertexInputType::Half3: return "half3";
				case VertexInputType::Half4: return "half4";
				default: return nullptr;
				}
			}

			bool ParseVertexInputSignature(const Json::Value& value,
												   List<VertexInputSignatureElement>& output,
												   String& error)
			{
				output.Clear();
				if (!value.IsArray())
				{
					error = SE_TEXT("ShaderArtifact vertex input signature must be an array.");
					return false;
				}
				for (auto it = value.Begin(); it != value.End(); ++it)
				{
					VertexInputSignatureElement element;
					String shaderType;
					if (!it->IsObject())
					{
						error = SE_TEXT("ShaderArtifact vertex input signature element must be an object.");
						return false;
					}
					if (!ReadString(*it, "semantic", element.Semantic, error) ||
						!ReadUint(*it, "semanticIndex", element.SemanticIndex, error) ||
						!ReadUint(*it, "location", element.Location, error) ||
						!ReadString(*it, "shaderType", shaderType, error))
					{
						return false;
					}
					element.Semantic.ToUpper();
					const char* typeName = nullptr;
					for (byte typeIndex = 0; typeIndex <= static_cast<byte>(VertexInputType::Half4); typeIndex++)
					{
						const VertexInputType candidate = static_cast<VertexInputType>(typeIndex);
						if (shaderType == StringAnsi(ShaderTypeName(candidate)).ToString())
						{
							element.ShaderType = candidate;
							typeName = ShaderTypeName(candidate);
							break;
						}
					}
					if (element.Semantic.IsEmpty() || element.Semantic.StartsWith(SE_TEXT("SV_")) || typeName == nullptr)
					{
						error = SE_TEXT("ShaderArtifact vertex input signature contains an invalid semantic or ShaderType.");
						return false;
					}
					for (int32 existing = 0; existing < output.Count(); existing++)
					{
						if ((output[existing].Semantic == element.Semantic &&
							 output[existing].SemanticIndex == element.SemanticIndex) ||
							output[existing].Location == element.Location)
						{
							error = SE_TEXT("ShaderArtifact vertex input signature contains a duplicated semantic or location.");
							return false;
						}
					}
					output.Add(element);
				}
				return true;
			}
		} // namespace VertexInputReader

		int32 GetStageMaskOrder(const String& stage)
		{
			if (stage == SE_TEXT("vs"))
			{
				return 0;
			}
			if (stage == SE_TEXT("hs"))
			{
				return 1;
			}
			if (stage == SE_TEXT("ds"))
			{
				return 2;
			}
			if (stage == SE_TEXT("gs"))
			{
				return 3;
			}
			if (stage == SE_TEXT("ps"))
			{
				return 4;
			}
			if (stage == SE_TEXT("cs"))
			{
				return 5;
			}
			return -1;
		}

		bool ValidateStageMask(const String& value, String& error)
		{
			const StringAnsi ansi(value);
			int32 tokenStart = 0;
			int32 previousOrder = -1;
			for (int32 index = 0; index <= ansi.Length(); index++)
			{
				if (index != ansi.Length() && ansi[index] != '|')
				{
					continue;
				}
				if (index == tokenStart)
				{
					error = SE_TEXT("ShaderArtifact stage mask contains an empty token.");
					return false;
				}
				const String token = StringAnsi(ansi.Get() + tokenStart, index - tokenStart).ToString();
				const int32 order = GetStageMaskOrder(token);
				if (order < 0 || order <= previousOrder)
				{
					error = SE_TEXT("ShaderArtifact stage mask is unknown, duplicated, or unordered.");
					return false;
				}
				previousOrder = order;
				tokenStart = index + 1;
			}
			return true;
		}

		bool ParseDescriptorRange(const Json::Value& value, ShaderIRDescriptorRange& output, String& error)
		{
			const Json::Value* flags = nullptr;
			if (!ReadString(value, "role", output.Role, error) || !ReadUint(value, "set", output.Set, error) || !ReadUint(value, "binding", output.Binding, error) || !ReadUint(value, "arrayElementBase", output.ArrayElementBase, error) || !ReadUint(value, "logicalElementStride", output.LogicalElementStride, error) || !ReadUint(value, "descriptorCount", output.DescriptorCount, error) || !ReadString(value, "descriptorType", output.DescriptorType, error) || !ReadString(value, "stageMask", output.StageMask, error) || !ReadArray(value, "flags", flags, error))
			{
				return false;
			}
			if (output.Role.IsEmpty() || output.DescriptorType.IsEmpty() || output.StageMask.IsEmpty() || output.LogicalElementStride == 0 || output.DescriptorCount == 0 || !ValidateStageMask(output.StageMask, error))
			{
				error = SE_TEXT("ShaderArtifact descriptor range has invalid required values.");
				return false;
			}
			for (auto it = flags->Begin(); it != flags->End(); ++it)
			{
				if (!it->IsString())
				{
					error = SE_TEXT("ShaderArtifact descriptor flag is not a string.");
					return false;
				}
				output.Flags.Add(StringAnsi(it->GetString(), static_cast<int32>(it->GetStringLength())).ToString());
			}
			return true;
		}

		bool ParseType(const Json::Value& value, ShaderIRTypeRecord& output, String& error)
		{
			const Json::Value* members = nullptr;
			const Json::Value* ranges = nullptr;
			if (!ReadUint(value, "id", output.Id, error) || !ReadString(value, "kind", output.Kind, error) || !ReadString(value, "name", output.Name, error) || !ReadUint(value, "uniformByteSize", output.UniformByteSize, error) || !ReadUint(value, "elementTypeId", output.ElementTypeId, error) || !ReadUint(value, "elementCount", output.ElementCount, error) || !ReadUint(value, "elementByteStride", output.ElementByteStride, error) || !ReadString(value, "resourceKind", output.ResourceKind, error) || !ReadString(value, "shape", output.Shape, error) || !ReadString(value, "access", output.Access, error) || !ReadArray(value, "members", members, error) || !ReadArray(value, "resourceRanges", ranges, error))
			{
				return false;
			}
			for (auto it = members->Begin(); it != members->End(); ++it)
			{
				ShaderIRMember member;
				if (!ReadString(*it, "name", member.Name, error) || !ReadUint(*it, "typeId", member.TypeId, error) || !ReadUint(*it, "uniformOffset", member.UniformOffset, error) || !ReadUint(*it, "resourceRangeOffset", member.ResourceRangeOffset, error) || !ReadUint(*it, "resourceIndexOffset", member.ResourceIndexOffset, error))
				{
					return false;
				}
				output.Members.Add(member);
			}
			for (auto it = ranges->Begin(); it != ranges->End(); ++it)
			{
				ShaderIRResourceRange range;
				if (!ReadString(*it, "resourceKind", range.ResourceKind, error) || !ReadUint(*it, "count", range.Count, error) || !ReadUint(*it, "baseIndex", range.BaseIndex, error))
				{
					return false;
				}
				if (range.Count == 0)
				{
					error = SE_TEXT("ShaderArtifact resource range count must be non-zero.");
					return false;
				}
				output.ResourceRanges.Add(range);
			}
			return true;
		}

		bool ParseBlock(const Json::Value& value, ShaderIRParameterBlock& output, String& error)
		{
			const Json::Value* bindings = nullptr;
			if (!ReadUint(value, "id", output.Id, error) || !ReadString(value, "name", output.Name, error) || !ReadUint(value, "elementTypeId", output.ElementTypeId, error) || !ReadUint(value, "uniformByteSize", output.UniformByteSize, error) || !ReadArray(value, "rangeBindings", bindings, error))
			{
				return false;
			}
			Json::Value::ConstMemberIterator defaultUniform;
			if (!RequireMember(value, "defaultUniformBuffer", defaultUniform, error))
			{
				return false;
			}
			if (!defaultUniform->value.IsNull())
			{
				output.HasDefaultUniformBuffer = true;
				if (!ParseDescriptorRange(defaultUniform->value, output.DefaultUniformBuffer, error) || output.DefaultUniformBuffer.Role != "uniformData")
				{
					if (error.IsEmpty())
					{
						error = SE_TEXT("ShaderArtifact default uniform buffer must use uniformData role.");
					}
					return false;
				}
			}
			if ((output.UniformByteSize == 0) == output.HasDefaultUniformBuffer)
			{
				error = SE_TEXT("ShaderArtifact uniform byte size and default uniform buffer do not agree.");
				return false;
			}
			for (auto it = bindings->Begin(); it != bindings->End(); ++it)
			{
				ShaderIRRangeBinding binding;
				const Json::Value* descriptors = nullptr;
				if (!ReadUint(*it, "rangeIndex", binding.RangeIndex, error) || !ReadString(*it, "flavor", binding.Flavor, error) || !ReadArray(*it, "descriptorRanges", descriptors, error))
				{
					return false;
				}
				Json::Value::ConstMemberIterator subBlock;
				if (!RequireMember(*it, "subBlockId", subBlock, error))
				{
					return false;
				}
				if (!subBlock->value.IsNull())
				{
					if (!subBlock->value.IsUint())
					{
						error = SE_TEXT("ShaderArtifact subBlockId must be uint or null.");
						return false;
					}
					binding.SubBlockId = static_cast<int32>(subBlock->value.GetUint());
				}
				for (auto descriptor = descriptors->Begin(); descriptor != descriptors->End(); ++descriptor)
				{
					ShaderIRDescriptorRange range;
					if (!ParseDescriptorRange(*descriptor, range, error))
					{
						return false;
					}
					binding.DescriptorRanges.Add(range);
				}
				const bool isSimple = binding.Flavor == SE_TEXT("simple");
				const bool isBlock = binding.Flavor == SE_TEXT("constantBuffer") || binding.Flavor == SE_TEXT("parameterBlock");
				if ((!isSimple && !isBlock) || (isSimple && (binding.SubBlockId >= 0 || binding.DescriptorRanges.Count() == 0)) || (isBlock && (binding.SubBlockId < 0 || binding.DescriptorRanges.Count() != 0)))
				{
					error = SE_TEXT("ShaderArtifact range binding shape is invalid.");
					return false;
				}
				output.RangeBindings.Add(binding);
			}
			return true;
		}

		const ShaderIRTypeRecord* FindLogicalResourceLeafType(
			const ShaderReflectionIR& layout,
			const uint32 typeId,
			const uint32 rangeIndex)
		{
			if (typeId >= static_cast<uint32>(layout.Types.Count()))
			{
				return nullptr;
			}

			const ShaderIRTypeRecord& type = layout.Types[typeId];
			if (rangeIndex >= static_cast<uint32>(type.ResourceRanges.Count()))
			{
				return nullptr;
			}
			if (type.Kind != SE_TEXT("Array") && type.Kind != SE_TEXT("Struct"))
			{
				// SamplerState and other terminal resource kinds also own one logical range.
				return rangeIndex == 0 ? &type : nullptr;
			}
			if (type.Kind == SE_TEXT("Array"))
			{
				// Arrays multiply each logical range count but preserve the element range order.
				return FindLogicalResourceLeafType(layout, type.ElementTypeId, rangeIndex);
			}
			if (type.Kind == SE_TEXT("Struct"))
			{
				for (int32 memberIndex = 0; memberIndex < type.Members.Count(); memberIndex++)
				{
					const ShaderIRMember& member = type.Members[memberIndex];
					if (member.TypeId >= static_cast<uint32>(layout.Types.Count()))
					{
						return nullptr;
					}
					const uint32 memberRangeCount =
						static_cast<uint32>(layout.Types[member.TypeId].ResourceRanges.Count());
					if (rangeIndex >= member.ResourceRangeOffset &&
						rangeIndex - member.ResourceRangeOffset < memberRangeCount)
					{
						return FindLogicalResourceLeafType(
							layout, member.TypeId, rangeIndex - member.ResourceRangeOffset);
					}
				}
			}
			return nullptr;
		}

		bool ValidateBlockTree(const ShaderReflectionIR& layout, const uint32 blockId, List<byte>& visitState, String& error)
		{
			if (blockId >= static_cast<uint32>(layout.ParameterBlocks.Count()))
			{
				error = SE_TEXT("ShaderArtifact parameter block references an unknown block.");
				return false;
			}
			if (visitState[blockId] != 0)
			{
				error = visitState[blockId] == 1 ? SE_TEXT("ShaderArtifact parameter block graph contains a cycle.") : SE_TEXT("ShaderArtifact parameter block is reached more than once.");
				return false;
			}
			visitState[blockId] = 1;
			const ShaderIRParameterBlock& block = layout.ParameterBlocks[blockId];
			const ShaderIRTypeRecord& type = layout.Types[block.ElementTypeId];
			if (block.RangeBindings.Count() != type.ResourceRanges.Count())
			{
				error = SE_TEXT("ShaderArtifact parameter block does not map every logical resource range.");
				return false;
			}
			for (int32 rangeIndex = 0; rangeIndex < type.ResourceRanges.Count(); rangeIndex++)
			{
				const ShaderIRRangeBinding& binding = block.RangeBindings[rangeIndex];
				const ShaderIRResourceRange& range = type.ResourceRanges[rangeIndex];
				const bool isBlock = binding.Flavor == SE_TEXT("constantBuffer") || binding.Flavor == SE_TEXT("parameterBlock");
				if (binding.RangeIndex != static_cast<uint32>(rangeIndex) || (range.ResourceKind == SE_TEXT("ParameterBlock")) != isBlock)
				{
					error = SE_TEXT("ShaderArtifact logical range and range binding flavor do not agree.");
					return false;
				}
				if (isBlock)
				{
					if (binding.SubBlockId < 0 || !ValidateBlockTree(layout, static_cast<uint32>(binding.SubBlockId), visitState, error))
					{
						return false;
					}
				}
				else
				{
					const ShaderIRTypeRecord* resourceType = FindLogicalResourceLeafType(
						layout, block.ElementTypeId, static_cast<uint32>(rangeIndex));
					if (resourceType == nullptr)
					{
						error = SE_TEXT("ShaderArtifact logical resource range does not resolve to a leaf type.");
						return false;
					}
					const bool requiresCounter = resourceType->Shape == SE_TEXT("6") &&
						(resourceType->Access == SE_TEXT("4") || resourceType->Access == SE_TEXT("5"));
					if (binding.DescriptorRanges.Count() < 1 || binding.DescriptorRanges.Count() > 2)
					{
						error = SE_TEXT("ShaderArtifact logical resources must contain one primary descriptor and at most one counter descriptor.");
						return false;
					}
					bool hasPrimary = false;
					bool hasCounter = false;
					String primaryStageMask;
					String counterStageMask;
					for (int32 descriptorIndex = 0; descriptorIndex < binding.DescriptorRanges.Count(); descriptorIndex++)
					{
						const ShaderIRDescriptorRange& descriptor = binding.DescriptorRanges[descriptorIndex];
						if (descriptor.DescriptorCount != range.Count)
						{
							error = SE_TEXT("ShaderArtifact descriptor count does not match its logical resource range.");
							return false;
						}
						if (descriptor.Role == "primary")
						{
							if (hasPrimary)
							{
								error = SE_TEXT("ShaderArtifact logical resource has multiple primary descriptors.");
								return false;
							}
							hasPrimary = true;
							primaryStageMask = descriptor.StageMask;
						}
						else if (descriptor.Role == "counter")
						{
							if (hasCounter || (descriptor.DescriptorType != SE_TEXT("RawBuffer") &&
								descriptor.DescriptorType != SE_TEXT("StorageBuffer")))
							{
								error = SE_TEXT("ShaderArtifact logical resource has an invalid counter descriptor.");
								return false;
							}
							hasCounter = true;
							counterStageMask = descriptor.StageMask;
						}
						else
						{
							error = SE_TEXT("ShaderArtifact logical resource uses an unknown physical descriptor role.");
							return false;
						}
					}
					if (!hasPrimary)
					{
						error = SE_TEXT("ShaderArtifact logical resource has no primary descriptor.");
						return false;
					}
					if (hasCounter != requiresCounter)
					{
						error = SE_TEXT("ShaderArtifact counter descriptor does not match the logical resource type.");
						return false;
					}
					if (hasCounter && primaryStageMask != counterStageMask)
					{
						error = SE_TEXT("ShaderArtifact primary and counter descriptors have different stage usage.");
						return false;
					}
				}
			}
			visitState[blockId] = 2;
			return true;
		}

		bool ValidateTypeTree(const ShaderReflectionIR& layout, const uint32 typeId, List<byte>& visitState, String& error)
		{
			if (typeId >= static_cast<uint32>(layout.Types.Count()))
			{
				error = SE_TEXT("ShaderArtifact type references an unknown type.");
				return false;
			}
			if (visitState[typeId] == 1)
			{
				error = SE_TEXT("ShaderArtifact type graph contains a cycle.");
				return false;
			}
			if (visitState[typeId] == 2)
			{
				return true;
			}
			visitState[typeId] = 1;
			const ShaderIRTypeRecord& type = layout.Types[typeId];
			if ((type.Kind == SE_TEXT("Array") || type.Kind == SE_TEXT("ParameterBlock")) && !ValidateTypeTree(layout, type.ElementTypeId, visitState, error))
			{
				return false;
			}
			for (int32 memberIndex = 0; memberIndex < type.Members.Count(); memberIndex++)
			{
				if (!ValidateTypeTree(layout, type.Members[memberIndex].TypeId, visitState, error))
				{
					return false;
				}
			}
			visitState[typeId] = 2;
			return true;
		}

		bool ValidateLayout(ShaderReflectionIR& layout, String& error)
		{
			if (layout.Schema != 3 || layout.Types.Count() == 0 || layout.ParameterBlocks.Count() == 0 || layout.RootBlockId >= static_cast<uint32>(layout.ParameterBlocks.Count()))
			{
				error = SE_TEXT("ShaderArtifact layout header is invalid.");
				return false;
			}
			for (int32 typeIndex = 0; typeIndex < layout.Types.Count(); typeIndex++)
			{
				const ShaderIRTypeRecord& type = layout.Types[typeIndex];
				if (type.Id != static_cast<uint32>(typeIndex) || type.Kind.IsEmpty())
				{
					error = SE_TEXT("ShaderArtifact type IDs are not contiguous.");
					return false;
				}
				for (int32 memberIndex = 0; memberIndex < type.Members.Count(); memberIndex++)
				{
					if (type.Members[memberIndex].TypeId >= static_cast<uint32>(layout.Types.Count()))
					{
						error = SE_TEXT("ShaderArtifact member references an unknown type.");
						return false;
					}
				}
				uint64 expectedBaseIndex = 0;
				for (int32 rangeIndex = 0; rangeIndex < type.ResourceRanges.Count(); rangeIndex++)
				{
					const ShaderIRResourceRange& range = type.ResourceRanges[rangeIndex];
					if (range.Count == 0 || expectedBaseIndex > Max_uint32 || range.BaseIndex != expectedBaseIndex)
					{
						error = SE_TEXT("ShaderArtifact resource range count or base index is invalid.");
						return false;
					}
					expectedBaseIndex += range.Count;
				}
			}
			for (int32 blockIndex = 0; blockIndex < layout.ParameterBlocks.Count(); blockIndex++)
			{
				const ShaderIRParameterBlock& block = layout.ParameterBlocks[blockIndex];
				if (block.Id != static_cast<uint32>(blockIndex) || block.ElementTypeId >= static_cast<uint32>(layout.Types.Count()))
				{
					error = SE_TEXT("ShaderArtifact parameter block is invalid.");
					return false;
				}
				for (int32 left = 0; left < block.RangeBindings.Count(); left++)
				{
					const ShaderIRRangeBinding& binding = block.RangeBindings[left];
					if (binding.SubBlockId >= static_cast<int32>(layout.ParameterBlocks.Count()))
					{
						error = SE_TEXT("ShaderArtifact range binding references an unknown block.");
						return false;
					}
					for (int32 right = left + 1; right < block.RangeBindings.Count(); right++)
					{
						if (binding.RangeIndex == block.RangeBindings[right].RangeIndex)
						{
							error = SE_TEXT("ShaderArtifact range binding index is duplicated.");
							return false;
						}
					}
				}
			}
			List<byte> visitState;
			visitState.Resize(layout.ParameterBlocks.Count());
			for (int32 blockIndex = 0; blockIndex < visitState.Count(); blockIndex++)
			{
				visitState[blockIndex] = 0;
			}
			if (!ValidateBlockTree(layout, layout.RootBlockId, visitState, error))
			{
				return false;
			}
			for (int32 blockIndex = 0; blockIndex < visitState.Count(); blockIndex++)
			{
				if (visitState[blockIndex] != 2)
				{
					error = SE_TEXT("ShaderArtifact parameter block is not reachable from rootBlockId.");
					return false;
				}
			}
			List<byte> typeVisitState;
			typeVisitState.Resize(layout.Types.Count());
			for (int32 typeIndex = 0; typeIndex < typeVisitState.Count(); typeIndex++)
			{
				typeVisitState[typeIndex] = 0;
			}
			if (!ValidateTypeTree(layout, layout.ParameterBlocks[layout.RootBlockId].ElementTypeId, typeVisitState, error))
			{
				return false;
			}
			for (int32 typeIndex = 0; typeIndex < typeVisitState.Count(); typeIndex++)
			{
				if (typeVisitState[typeIndex] != 2)
				{
					error = SE_TEXT("ShaderArtifact type is not reachable from rootBlockId.");
					return false;
				}
			}
			if (!ValidateShaderPhysicalDescriptorLayout(layout, error))
			{
				return false;
			}
			if (BuildPipelineLayoutFingerprint(layout) != layout.PipelineLayoutFingerprint)
			{
				error = SE_TEXT("ShaderArtifact pipeline layout fingerprint mismatch.");
				return false;
			}
			return true;
		}

		bool ParseStage(const Json::Value& value, ShaderStageRecord& output, String& error)
		{
			String stageName;
			String encodedCode;
			String codeHash;
			uint32 outputControlPoints = 0;
			if (!ReadString(value, "stage", stageName, error) || !ReadString(value, "entryPoint", output.EntryPoint, error) || !ReadUint(value, "outputControlPoints", outputControlPoints, error) || !ReadString(value, "code", encodedCode, error) || !ReadString(value, "codeHash", codeHash, error))
			{
				return false;
			}
			const StringAnsi stageAnsi(stageName);
            if (!ParseShaderStage(stageAnsi.Get(), output.Stage) || output.Stage == ShaderStage::Max ||
                encodedCode.IsEmpty())
			{
				error = SE_TEXT("ShaderArtifact stage is invalid.");
				return false;
			}

			// Vertex Stage 必须显式携带签名；其他 Stage 出现该字段说明缓存结构归属错误。
			Json::Value::ConstMemberIterator signature = value.FindMember("vertexInputSignature");
			if (output.Stage == ShaderStage::Vertex)
			{
				if (signature == value.MemberEnd() || !VertexInputReader::ParseVertexInputSignature(
														  signature->value, output.VertexInputSignature, error))
				{
					if (error.IsEmpty())
					{
						error = SE_TEXT("ShaderArtifact vertex stage is missing vertexInputSignature.");
					}
					return false;
				}
			}
			else if (signature != value.MemberEnd())
			{
				error = SE_TEXT("ShaderArtifact non-vertex stage cannot contain vertexInputSignature.");
				return false;
			}
			if ((output.Stage == ShaderStage::Hull && (outputControlPoints == 0 || outputControlPoints > 32)) ||
				(output.Stage != ShaderStage::Hull && outputControlPoints != 0))
			{
				error = SE_TEXT("ShaderArtifact stage output control points are invalid.");
				return false;
			}
			output.OutputControlPoints = static_cast<int32>(outputControlPoints);
			const StringAnsi encodedAnsi(encodedCode);
			Encoding::Base64::Decode(encodedAnsi.Get(), encodedAnsi.Length(), output.Code);
			if (output.Code.Count() < 4 || (output.Code.Count() & 3) != 0 || output.Code[0] != 0x03 || output.Code[1] != 0x02 || output.Code[2] != 0x23 || output.Code[3] != 0x07 || ComputeSHA256Hex(output.Code.Get(), output.Code.Count()) != codeHash)
			{
				error = SE_TEXT("ShaderArtifact stage code is invalid.");
				return false;
			}
			return true;
		}

		bool ParseTarget(const Json::Value& value, ShaderTargetRecord& output, String& error)
		{
			String shaderProfile;
			String featureLevel;
			const Json::Value* variants = nullptr;
			if (!ReadString(value, "shaderProfile", shaderProfile, error) ||
				!ReadArray(value, "variants", variants, error))
			{
				return false;
			}


			for (int32 index = 0; index < static_cast<int32>(ShaderProfile::MAX); index++)
			{
				if (ToString(static_cast<ShaderProfile>(index)) == shaderProfile)
				{
					output.Target = static_cast<ShaderProfile>(index);
				}
			}

			if (output.Target == ShaderProfile::Unknown || variants->Empty())
			{
				error = SE_TEXT("ShaderArtifact target identity is invalid.");
				return false;
			}

			for (auto it = variants->Begin(); it != variants->End(); ++it)
			{
				ShaderVariantRecord variant;
				const Json::Value* stages = nullptr;
				Json::Value::ConstMemberIterator layout;
			    String variantID;
				if (!ReadString(*it, "variant", variantID, error) ||
				    !RequireMember(*it, "layout", layout, error) ||
				    !layout->value.IsObject() ||
				    !ReadArray(*it, "stages", stages, error) || stages->Empty())
				{
					return false;
				}

			    variant.VariantID = StringID(variantID);

				const Json::Value* types = nullptr;
				const Json::Value* blocks = nullptr;
				if (!ReadUint(layout->value, "schema", variant.Layout.Schema, error) || 
				    !ReadUint(layout->value, "rootBlockId", variant.Layout.RootBlockId, error) || 
				    !ReadString(layout->value, "pipelineLayoutFingerprint", variant.Layout.PipelineLayoutFingerprint, error) || 
				    !ReadArray(layout->value, "types", types, error) || 
				    !ReadArray(layout->value, "parameterBlocks", blocks, error))
				{
					return false;
				}

				for (auto type = types->Begin(); type != types->End(); ++type)
				{
					ShaderIRTypeRecord record;
					if (!ParseType(*type, record, error))
					{
						return false;
					}
					variant.Layout.Types.Add(record);
				}
				for (auto block = blocks->Begin(); block != blocks->End(); ++block)
				{
					ShaderIRParameterBlock record;
					if (!ParseBlock(*block, record, error))
					{
						return false;
					}
					variant.Layout.ParameterBlocks.Add(record);
				}
				if (!ValidateLayout(variant.Layout, error))
				{
					return false;
				}
				for (auto stage = stages->Begin(); stage != stages->End(); ++stage)
				{
					ShaderStageRecord record;
					if (!ParseStage(*stage, record, error))
					{
						return false;
					}
					for (int32 existing = 0; existing < variant.Stages.Count(); existing++)
					{
						if (variant.Stages[existing].Stage == record.Stage)
						{
							error = SE_TEXT("ShaderArtifact variant has duplicate stages.");
							return false;
						}
					}
					variant.Stages.Add(record);
				}
				bool hasCompute = false;
				bool hasVertex = false;
				bool hasPixel = false;
				for (int32 stageIndex = 0; stageIndex < variant.Stages.Count(); stageIndex++)
				{
                    hasCompute |= variant.Stages[stageIndex].Stage == ShaderStage::Compute;
					hasVertex |= variant.Stages[stageIndex].Stage == ShaderStage::Vertex;
                    hasPixel |= variant.Stages[stageIndex].Stage == ShaderStage::Pixel;
				}
				if ((hasCompute && variant.Stages.Count() != 1) || (!hasCompute && (!hasVertex || !hasPixel)))
				{
					error = SE_TEXT("ShaderArtifact variant stage contract is invalid.");
					return false;
				}
				for (int32 existing = 0; existing < output.Variants.Count(); existing++)
				{
					if (output.Variants[existing].VariantID == variant.VariantID)
					{
						error = SE_TEXT("ShaderArtifact target has duplicate variants.");
						return false;
					}
				}
				output.Variants.Add(variant);
			}
			return true;
		}

		// 逻辑签名是 Program 合约：语义/类型跨 Target 稳定，同一 Target 的 Location 跨 Variant 稳定。
		namespace VertexInputReader
		{
			bool SameSignature(const List<VertexInputSignatureElement>& a,
							   const List<VertexInputSignatureElement>& b,
							   const bool includeLocation)
			{
				if (a.Count() != b.Count())
				{
					return false;
				}
				for (int32 index = 0; index < a.Count(); index++)
				{
					const VertexInputSignatureElement& lhs = a[index];
					const VertexInputSignatureElement* rhs = nullptr;
					for (int32 otherIndex = 0; otherIndex < b.Count(); otherIndex++)
					{
						if (b[otherIndex].Semantic == lhs.Semantic && b[otherIndex].SemanticIndex == lhs.SemanticIndex)
						{
							rhs = &b[otherIndex];
							break;
						}
					}
					if (rhs == nullptr || lhs.ShaderType != rhs->ShaderType ||
						(includeLocation && lhs.Location != rhs->Location))
					{
						return false;
					}
				}
				return true;
			}

			bool ValidateProgramVertexInput(const ShaderProgramRecord& program, String& error)
			{
				List<VertexInputSignatureElement> programSignature;
				bool hasProgramSignature = false;
				for (int32 targetIndex = 0; targetIndex < program.Targets.Count(); targetIndex++)
				{
					const ShaderTargetRecord& target = program.Targets[targetIndex];
					List<VertexInputSignatureElement> targetSignature;
					bool hasTargetSignature = false;
					for (int32 variantIndex = 0; variantIndex < target.Variants.Count(); variantIndex++)
					{
						const ShaderVariantRecord& variant = target.Variants[variantIndex];
						for (int32 stageIndex = 0; stageIndex < variant.Stages.Count(); stageIndex++)
						{
							const ShaderStageRecord& stage = variant.Stages[stageIndex];
							if (stage.Stage != ShaderStage::Vertex)
							{
								continue;
							}
							if (!hasProgramSignature)
							{
								programSignature = stage.VertexInputSignature;
								hasProgramSignature = true;
							}
							else if (!SameSignature(programSignature, stage.VertexInputSignature, false))
							{
								error = SE_TEXT("ShaderArtifact vertex input semantic/type changed between variants or targets.");
								return false;
							}
							if (!hasTargetSignature)
							{
								targetSignature = stage.VertexInputSignature;
								hasTargetSignature = true;
							}
							else if (!SameSignature(targetSignature, stage.VertexInputSignature, true))
							{
								error = SE_TEXT("ShaderArtifact vertex input locations changed between variants of one target.");
								return false;
							}
						}
					}
				}
				return true;
			}
		} // namespace VertexInputReader
	} // namespace

	bool ShaderArtifactReader::Read(const byte* data, const int32 length, ShaderArtifact& artifact, String& error)
	{
		artifact = ShaderArtifact();
		error = String::Empty;
		if (data == nullptr || length <= 0)
		{
			error = SE_TEXT("ShaderArtifact data is empty.");
			return false;
		}
		Json::Document document;
		document.Parse(reinterpret_cast<const char*>(data), length);
		if (document.HasParseError() || !document.IsObject())
		{
			error = SE_TEXT("ShaderArtifact data is not valid JSON.");
			return false;
		}
        if (!ReadString(document, "format", artifact.Format, error) || !ReadUint(document, "version", artifact.Version, error) || !ReadString(document, "compilerBuildTag", artifact.CompilerBuildTag, error) ||
            artifact.Format != SE_TEXT("SLC2") || artifact.Version != 6)
        {
			if (error.IsEmpty())
			{
				error = SE_TEXT("ShaderArtifact header is invalid.");
			}
			return false;
		}
        const Json::Value* materialParameters = nullptr;
        if (!ReadArray(document, "materialParameters", materialParameters, error))
        {
            return false;
        }

        for (auto it = materialParameters->Begin(); it != materialParameters->End(); ++it)
        {
            ShaderMaterialParameter parameter;
            uint32 type;
            StringAnsi defaultValue = StringAnsi::Empty;
            if (!ReadString(*it, "name", parameter.Name, error))
            {
                return false;
            }

			String temp;
			if (!ReadString(*it, "shaderName", temp, error))
            {
                return false;
            }
			parameter.ShaderName = StringID(temp);

			if (!ReadUint(*it, "type", type, error))
            {
                return false;
            }

			if (it->FindMember("defaultValue") != it->MemberEnd() && !ReadString(*it, "defaultValue", defaultValue, error))
            {
                return false;
            }

            parameter.Type = static_cast<MaterialParameterType>(type);
            if (type > 255 || parameter.ShaderName == StringID::Invalid || (parameter.GetValueSize() == 0 && parameter.Type != MaterialParameterType::Texture && parameter.Type != MaterialParameterType::CubeTexture))
            {
                error = SE_TEXT("ShaderArtifact material parameter type or default value size is invalid.");
                return false;
            }

            if (defaultValue != StringAnsi::Empty)
            {
                const int32 valueSize = static_cast<int32>(parameter.GetValueSize());
                if (defaultValue.Length() != Encoding::Base64::EncodeLength(valueSize))
                {
                    error = SE_TEXT("ShaderArtifact material parameter default value size is invalid.");
                    return false;
                }

                if (valueSize != 0)
                {
                    parameter.DefaultValue.Allocate(valueSize);
                    Encoding::Base64::Decode(defaultValue.Get(), defaultValue.Length(), parameter.DefaultValue.Get());
                }
            }

            for (const ShaderMaterialParameter& existing : artifact.MaterialParameters)
            {
                if (existing.ShaderName == parameter.ShaderName)
                {
                    error = SE_TEXT("ShaderArtifact material parameter path is duplicated.");
                    return false;
                }
            }
            artifact.MaterialParameters.Add(MoveTemp(parameter));
        }

        const Json::Value* programs = nullptr;
		if (!ReadArray(document, "programs", programs, error) || programs->Empty())
		{
			return false;
		}

		for (auto it = programs->Begin(); it != programs->End(); ++it)
		{
			ShaderProgramRecord program;
			const Json::Value* groups = nullptr;
			const Json::Value* targets = nullptr;
			if (!ReadString(*it, "programId", program.ProgramId, error))
			{
				return false;
			}
			if ((*it).FindMember("vertexBufferLayout") != (*it).MemberEnd())
			{
				error = SE_TEXT("ShaderArtifact v4 must not contain a Program vertexBufferLayout.");
				return false;
			}
			if (!ReadArray(*it, "variantGroups", groups, error) || !ReadArray(*it, "targets", targets, error) ||
				program.ProgramId.IsEmpty() || targets->Empty())
			{
				return false;
			}
			for (auto group = groups->Begin(); group != groups->End(); ++group)
			{
				ShaderMacroGroup record;
				const Json::Value* members = nullptr;
                if (!ReadString(*group, "name", record.Name, error) || !ReadArray(*group, "members", members, error) || !ReadString(*group, "default", record.DefaultMember, error) || members->Empty())
                {
					return false;
				}
				for (auto member = members->Begin(); member != members->End(); ++member)
				{
					if (!member->IsString())
					{
						error = SE_TEXT("ShaderArtifact variant group member is invalid.");
						return false;
					}
                    record.Members.Add(member->GetText());
				}
				program.VariantGroups.Add(record);
			}
            if (!ShaderVariantPlanner::ValidateGroups(program.VariantGroups, error))
            {
                return false;
            }
            for (auto target = targets->Begin(); target != targets->End(); ++target)
			{
				ShaderTargetRecord record;
				if (!ParseTarget(*target, record, error))
				{
					return false;
				}
				for (int32 existing = 0; existing < program.Targets.Count(); existing++)
				{
					if (program.Targets[existing].Target == record.Target)
					{
						error = SE_TEXT("ShaderArtifact program has duplicate targets.");
						return false;
					}
				}
				program.Targets.Add(record);
			}
			if (!VertexInputReader::ValidateProgramVertexInput(program, error))
			{
				return false;
			}
			for (int32 existing = 0; existing < artifact.Programs.Count(); existing++)
			{
				if (artifact.Programs[existing].ProgramId == program.ProgramId)
				{
					error = SE_TEXT("ShaderArtifact has duplicate ProgramId values.");
					return false;
				}
			}
			artifact.Programs.Add(program);
		}
		return true;
	}

	bool ShaderArtifactReader::Read(const List<byte>& data, ShaderArtifact& artifact, String& error)
	{
		return Read(data.Get(), data.Count(), artifact, error);
	}

	bool ShaderArtifactReader::ReadAndValidate(const byte* data, const int32 length, String& error)
	{
		ShaderArtifact artifact;
		return Read(data, length, artifact, error);
	}

	bool ShaderArtifactReader::ReadAndValidate(const List<byte>& data, String& error)
	{
		return ReadAndValidate(data.Get(), data.Count(), error);
	}
}
