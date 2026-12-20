using System;
using System.Collections.Generic;
using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    [CustomEditor(typeof(WaterBody))]
    internal sealed class WaterEditor : ActorEditor
    {
        private readonly List<(Guid Id, string Name, string Group, MaterialParameterType Type, bool IsPublic,
            string TypeName, string[] EnumNames, int[] EnumValues, CheckablePropertyNameLabel Label)> m_Parameters = new();
        private MaterialInstance m_Instance;
        private WaterBody m_Water;
        private bool m_Refreshing;

        public override void Initialize(LayoutElementsContainer layout)
        {
            base.Initialize(layout);
            m_Parameters.Clear();
            m_Water = null;
            m_Instance = null;
            if (Values.Count != 1 || Values[0] is not WaterBody water)
            {
                return;
            }

            m_Water = water;
            m_Instance = water.GetMaterialInstance();
            if (m_Instance == null)
            {
                return;
            }

            Dictionary<string, GroupElement> groups = new();
            for (int index = 0; index < m_Instance.GetParametersCount(); index++)
            {
                MaterialParameter parameter = m_Instance.GetParameter(index);
                Type type = MaterialWindow.ParameterValues.GetValueType(parameter.ParameterType);
                string[] enumNames = Array.Empty<string>();
                int[] enumValues = Array.Empty<int>();
                if (parameter.ParameterType == MaterialParameterType.Integer)
                {
                    enumNames = parameter.GetEnumNames() ?? Array.Empty<string>();
                    enumValues = parameter.GetEnumValues() ?? Array.Empty<int>();
                }
                bool finiteOnly = parameter.Name is "Wave Edge Fade" or "Flow Mode" or "Flow Map" or "Flow Period";
                if (!parameter.IsPublic || type == null || (water is Ocean && finiteOnly))
                {
                    m_Parameters.Add((parameter.ParameterID, parameter.Name, parameter.Group, parameter.ParameterType,
                        parameter.IsPublic, parameter.TypeName, enumNames, enumValues, null));
                    continue;
                }
                string name = parameter.Group;
                if (string.IsNullOrEmpty(name))
                {
                    name = "Parameters";
                }
                if (!groups.TryGetValue(name, out GroupElement group))
                {
                    group = layout.Group(name);
                    groups.Add(name, group);
                }

                Guid id = parameter.ParameterID;
                MaterialWindow.ParameterValues values = new(GetEditableMaterial, OnParameterEdited, id, type);
                CheckablePropertyNameLabel label = new(parameter.Name);
                label.CheckBox.Checked = parameter.IsOverride;
                label.CheckChanged += changed =>
                {
                    if (!m_Refreshing && !values.SetOverride(changed.CheckBox.Checked))
                    {
                        RebuildLayoutOnRefresh();
                    }
                };
                CustomEditor editor = null;
                if (enumValues.Length > 0)
                {
                    editor = new MaterialWindow.ParameterEnumEditor(enumNames, enumValues);
                }
                group.AddPropertyItem(label).Property(parameter.Name, values, editor);
                label.UpdateStyle();
                m_Parameters.Add((id, parameter.Name, parameter.Group, parameter.ParameterType,
                    parameter.IsPublic, parameter.TypeName, enumNames, enumValues, label));
            }
        }

        private MaterialBase GetEditableMaterial()
        {
            if (m_Water == null || m_Water.GetMaterialInstance() != m_Instance)
            {
                return null;
            }
            return m_Instance;
        }

        private void OnParameterEdited(string error)
        {
            if (error != null)
            {
                RebuildLayoutOnRefresh();
                return;
            }
            if (m_Water.Scene != null)
            {
                Editor.Instance.Scene.MarkSceneEdited(m_Water.Scene);
            }
        }

        public override void Refresh()
        {
            base.Refresh();
            if (m_Water == null)
            {
                return;
            }
            MaterialInstance current = m_Water.GetMaterialInstance();
            if (current != m_Instance || (current != null && current.GetParametersCount() != m_Parameters.Count))
            {
                RebuildLayoutOnRefresh();
                return;
            }
            if (current == null)
            {
                return;
            }

            // Never retain native parameter wrappers across an asset reload.
            m_Refreshing = true;
            try
            {
                for (int i = 0; i < m_Parameters.Count; i++)
                {
                    MaterialParameter parameter = current.GetParameter(i);
                    if (parameter == null || parameter.ParameterID != m_Parameters[i].Id || parameter.Name != m_Parameters[i].Name ||
                        parameter.Group != m_Parameters[i].Group || parameter.ParameterType != m_Parameters[i].Type ||
                        parameter.IsPublic != m_Parameters[i].IsPublic || parameter.TypeName != m_Parameters[i].TypeName ||
                        (parameter.ParameterType == MaterialParameterType.Integer &&
                         (!m_Parameters[i].EnumNames.AsSpan().SequenceEqual(parameter.GetEnumNames()) ||
                          !m_Parameters[i].EnumValues.AsSpan().SequenceEqual(parameter.GetEnumValues()))))
                    {
                        RebuildLayoutOnRefresh();
                        return;
                    }
                    CheckablePropertyNameLabel label = m_Parameters[i].Label;
                    if (label != null)
                    {
                        label.CheckBox.Checked = parameter.IsOverride;
                        label.UpdateStyle();
                    }
                }
            }
            finally
            {
                m_Refreshing = false;
            }
        }
    }
}
