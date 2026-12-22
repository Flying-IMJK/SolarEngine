using System;

namespace SE.Editor
{
    // Resolve by asset and parameter identity on each replay. Parameter wrappers
    // are owned by the native material and may be replaced by a reload.
    internal sealed class MaterialAction : IUndoAction, ISceneEditAction
    {
        private readonly Guid m_Material;
        private readonly Guid m_Parameter;
        private readonly Guid m_Water;
        private readonly string m_Group;
        private readonly StoredValue m_Before;
        private readonly bool m_WasOverride;
        private StoredValue m_After;
        private bool m_IsOverride;
        public string ActionString { get; }

        public MaterialAction(MaterialBase material, MaterialParameter parameter, WaterBody water)
        {
            m_Material = material.ID;
            m_Parameter = parameter.ParameterID;
            if (water != null)
            {
                m_Water = water.ID;
            }
            m_Before = new StoredValue(parameter.Value);
            m_WasOverride = parameter.IsOverride;
            ActionString = "Edit " + parameter.Name;
        }

        public MaterialAction(MaterialBase material, string group)
        {
            m_Material = material.ID;
            m_Group = group;
            m_Before = new StoredValue(material.GetVariantSelection(group));
            m_WasOverride = material is MaterialInstance instance && instance.IsVariantOverridden(group);
            ActionString = "Edit variant " + group;
        }

        public IUndoAction Finish(MaterialBase material)
        {
            if (material == null || material.ID != m_Material)
            {
                return null;
            }
            if (m_Group != null)
            {
                m_After = new StoredValue(material.GetVariantSelection(m_Group));
                m_IsOverride = material is MaterialInstance instance && instance.IsVariantOverridden(m_Group);
            }
            else
            {
                MaterialParameter parameter = material.GetParameter(m_Parameter);
                if (parameter == null)
                {
                    return null;
                }
                m_After = new StoredValue(parameter.Value);
                m_IsOverride = parameter.IsOverride;
            }
            if (m_Before.SameAs(m_After) && m_WasOverride == m_IsOverride)
            {
                return null;
            }
            return this;
        }

        public void MarkSceneEdited(SceneModule sceneModule)
        {
            if (m_Water != Guid.Empty)
            {
                sceneModule.MarkSceneEdited(sceneModule.GetActorNode(m_Water)?.ParentScene);
            }
        }

        public void Undo() => Restore(m_Before, m_WasOverride);
        public void Do() => Restore(m_After, m_IsOverride);

        private void Restore(StoredValue snapshot, bool overridden)
        {
            MaterialBase material;
            if (m_Water != Guid.Empty)
            {
                WaterBody water = Editor.Instance.Scene.GetActorNode(m_Water)?.Actor as WaterBody;
                material = water?.GetMaterialInstance();
            }
            else
            {
                material = AssetContent.GetAsset(m_Material) as MaterialBase;
            }
            if (material == null || !material.IsLoaded())
            {
                throw new InvalidOperationException($"Cannot restore unloaded material {m_Material}.");
            }
            if (m_Group != null)
            {
                bool applied;
                if (!overridden && material is MaterialInstance instance)
                {
                    applied = instance.ClearVariantOverride(m_Group);
                }
                else
                {
                    applied = material.SetVariantSelection(m_Group, (string)snapshot.Read());
                }
                if (!applied)
                {
                    throw new InvalidOperationException($"Cannot restore variant {m_Group} of material {m_Material}.");
                }
                return;
            }
            MaterialParameter parameter = material.GetParameter(m_Parameter);
            if (parameter == null || !parameter.IsPublic)
            {
                throw new InvalidOperationException($"Cannot edit parameter {m_Parameter} of material {m_Material}.");
            }
            MaterialParameterSetResult result = parameter.TrySetValue(snapshot.Read());
            if (result != MaterialParameterSetResult.Success)
            {
                throw new InvalidOperationException($"Cannot restore parameter {parameter.Name} of material {m_Material} ({result}).");
            }
            parameter.IsOverride = overridden;
        }

        public void Dispose() { }
    }
}
