using System;
using System.Collections.Generic;
using System.Linq;

namespace SE.Editor
{
    internal sealed class ModelAction : IUndoAction
    {
        // Native slots can move during a resize. Keep only their contents and mesh indices.
        private readonly record struct Slot(Guid Material, string Name, ShadowsCastingMode Shadows);
        private sealed class State
        {
            internal readonly float Minimum;
            internal readonly Slot[] Slots;
            internal readonly float[] Sizes;
            internal readonly Dictionary<(int Lod, int Mesh), int> Assignments = new();

            internal State(ModelBase model)
            {
                Minimum = model.MinScreenSize;
                Slots = model.MaterialSlots.Select(slot => new Slot(slot.Material?.ID ?? Guid.Empty, slot.Name, slot.ShadowsMode)).ToArray();
                // Slot resizing affects every LOD, including meshes whose geometry is still streaming.
                Sizes = new float[model.GetLODsCount()];
                for (int lod = 0; lod < Sizes.Length; lod++)
                {
                    Sizes[lod] = model.GetLOD(lod).ScreenSize;
                    model.GetMeshes(out MeshBase[] meshes, lod);
                    for (int i = 0; i < meshes.Length; i++)
                    {
                        Assignments.Add((lod, i), meshes[i].MaterialSlotIndex);
                    }
                }
            }
        }

        private readonly Guid m_Model;
        private readonly State m_Before;
        private State m_After;
        public string ActionString { get; }

        public ModelAction(ModelBase model, string name)
        {
            ActionString = name;
            m_Model = model.ID;
            m_Before = new State(model);
        }

        public IUndoAction Finish(ModelBase model)
        {
            if (model == null || model.ID != m_Model || !model.IsLoaded() || model.GetLODsCount() != m_Before.Sizes.Length)
            {
                return null;
            }
            m_After = new State(model);
            if (m_Before.Minimum == m_After.Minimum && m_Before.Slots.SequenceEqual(m_After.Slots) &&
                m_Before.Sizes.SequenceEqual(m_After.Sizes) && m_Before.Assignments.SequenceEqual(m_After.Assignments))
            {
                return null;
            }
            return this;
        }

        public void Do() => Restore(m_After, m_Before);
        public void Undo() => Restore(m_Before, m_After);

        private void Restore(State target, State source)
        {
            if (AssetContent.GetAsset(m_Model) is not ModelBase model || !model.IsLoaded() || model.GetLODsCount() != target.Sizes.Length)
            {
                throw new InvalidOperationException($"Cannot restore the recorded LODs of model {m_Model}.");
            }
            bool resize = target.Slots.Length != source.Slots.Length;
            if (resize)
            {
                model.SetupMaterialSlots(target.Slots.Length);
            }
            MaterialSlot[] slots = model.MaterialSlots;
            if (slots.Length != target.Slots.Length)
            {
                throw new InvalidOperationException($"Cannot restore material slots of model {m_Model}.");
            }
            for (int i = 0; i < slots.Length; i++)
            {
                Slot slot = target.Slots[i];
                if (!resize && slot == source.Slots[i])
                {
                    continue;
                }
                MaterialBase material = null;
                if (slot.Material != Guid.Empty)
                {
                    material = AssetContent.Load(slot.Material) as MaterialBase;
                    if (material == null || !material.IsLoaded())
                    {
                        throw new InvalidOperationException($"Cannot load material {slot.Material} for slot {i} of model {m_Model}.");
                    }
                }
                slots[i].Material = material;
                slots[i].Name = slot.Name;
                slots[i].ShadowsMode = slot.Shadows;
            }
            if (target.Minimum != source.Minimum)
            {
                model.MinScreenSize = target.Minimum;
            }
            for (int lod = 0; lod < target.Sizes.Length; lod++)
            {
                if (target.Sizes[lod] != source.Sizes[lod])
                {
                    model.GetLOD(lod).ScreenSize = target.Sizes[lod];
                }
            }
            foreach (((int Lod, int Mesh) key, int index) in target.Assignments)
            {
                if (index != source.Assignments[key] || resize)
                {
                    model.GetMesh(key.Mesh, key.Lod).MaterialSlotIndex = index;
                }
            }
        }

        public void Dispose() { }
    }
}
