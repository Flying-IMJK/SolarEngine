using System;
using System.Collections.Generic;
using System.Reflection;
using SE.GUI;

namespace SE.Editor
{
    [CustomEditor(typeof(PostFxVolume))]
    internal sealed class PostFxVolumeEditor : ActorEditor
    {
        protected override List<ItemInfo> GetItemsForType(Type type)
        {
            List<ItemInfo> items = base.GetItemsForType(type);
            items.RemoveAll(item => item.Info.DeclaringType == typeof(PostFxVolume) &&
                item.Info is PropertyInfo property && property.PropertyType.IsDefined(typeof(FlagsAttribute), false));
            return items;
        }

        protected override void SpawnProperty(LayoutElementsContainer itemLayout, ValueContainer itemValues, ItemInfo item)
        {
            if (item.Name == nameof(PostFxVolume.Settings))
            {
                itemLayout.Object(itemValues, new SettingsEditor(Values));
                return;
            }
            base.SpawnProperty(itemLayout, itemValues, item);
        }

        private sealed class SettingsEditor : CustomEditor
        {
            private readonly ValueContainer m_Volumes;

            public SettingsEditor(ValueContainer volumes)
            {
                m_Volumes = volumes;
            }

            public override void Initialize(LayoutElementsContainer layout)
            {
                // Keep Settings and its effect structs in the editor tree so a leaf edit
                // writes each selected actor's own struct back through PostFxVolume.Settings.
                List<ItemInfo> effects = GenericEditor.GetItemsForType(typeof(PostProcessSettings), false, true);
                effects.Sort();
                foreach (ItemInfo effect in effects)
                {
                    string maskName = effect.Name + "Override";
                    PropertyInfo mask = typeof(PostFxVolume).GetProperty(maskName)
                        ?? throw new MissingMemberException(typeof(PostFxVolume).FullName, maskName);
                    layout.Property(effect.DisplayName, effect.GetValues(Values), new EffectEditor(m_Volumes, mask), effect.TooltipText);
                }
            }
        }

        private sealed class EffectEditor : GenericEditor
        {
            private readonly ValueContainer m_Volumes;
            private readonly PropertyInfo m_Mask;
            private readonly List<(CheckablePropertyNameLabel Label, int Bit)> m_Rows = new();

            public EffectEditor(ValueContainer volumes, PropertyInfo mask)
            {
                m_Volumes = volumes;
                m_Mask = mask;
            }

            protected override List<ItemInfo> GetItemsForType(Type type)
            {
                List<ItemInfo> items = base.GetItemsForType(type);
                // Some fields already carry the enclosing effect's title (e.g. Auto Exposure).
                string effectTitle = ((GroupElement)Layout).Panel.HeaderText;
                foreach (ItemInfo item in items)
                {
                    if (item.Display?.Group == effectTitle)
                    {
                        item.Display = null;
                    }
                }
                return items;
            }

            protected override void SpawnProperty(LayoutElementsContainer itemLayout, ValueContainer itemValues, ItemInfo item)
            {
                int bit = Convert.ToInt32(Enum.Parse(m_Mask.PropertyType, item.Name));
                CheckablePropertyNameLabel label = new CheckablePropertyNameLabel(item.DisplayName);
                itemLayout.AddPropertyItem(label, item.TooltipText).Object(itemValues, item.OverrideEditor);
                label.CheckChanged += changed => SetOverride(bit, changed);
                m_Rows.Add((label, bit));
            }

            private void SetOverride(int bit, CheckablePropertyNameLabel label)
            {
                if (IsSetBlocked || !CanEditValue)
                {
                    return;
                }
                using UndoMultiBlock record = new(Presenter.Undo, m_Volumes, "Change Override");
                foreach (PostFxVolume volume in m_Volumes)
                {
                    int mask = Convert.ToInt32(m_Mask.GetValue(volume));
                    int updated = label.CheckBox.Checked ? mask | bit : mask & ~bit;
                    if (updated != mask)
                    {
                        m_Mask.SetValue(volume, Enum.ToObject(m_Mask.PropertyType, updated));
                    }
                }
                label.LinkedEditor.SetReadOnly(!label.CheckBox.Checked);
                Presenter.OnModified();
            }

            public override void Refresh()
            {
                base.Refresh();
                // Read each actor's mask once per effect. Differing bits get a mixed checkbox.
                int common = -1;
                int combined = 0;
                foreach (PostFxVolume volume in m_Volumes)
                {
                    int mask = Convert.ToInt32(m_Mask.GetValue(volume));
                    common &= mask;
                    combined |= mask;
                }
                foreach ((CheckablePropertyNameLabel label, int bit) in m_Rows)
                {
                    bool enabled = (common & bit) != 0;
                    label.CheckBox.State = enabled ? CheckBoxState.Checked :
                        (combined & bit) != 0 ? CheckBoxState.Intermediate : CheckBoxState.Default;
                    label.LinkedEditor.SetReadOnly(!enabled);
                }
            }

            protected override void Deinitialize()
            {
                m_Rows.Clear();
                base.Deinitialize();
            }
        }
    }
}
