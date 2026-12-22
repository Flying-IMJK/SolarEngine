using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;

namespace SE.Editor
{
    internal sealed class ObjectSnapshot
    {
        // Parents precede their children. Replacing a parent invalidates all its old paths.
        private sealed class Entry
        {
            public MemberInfoPath Path;
            public StoredValue Before;
            public object Instance;
            public int End;
            public int Count;
            public object[] Keys;
        }

        private readonly List<Entry> m_Entries = new();
        internal object Target { get; }

        public ObjectSnapshot(object target)
        {
            ArgumentNullException.ThrowIfNull(target);
            Target = target;
            HashSet<object> ancestors = new(ReferenceEqualityComparer.Instance) { target };
            CaptureMembers(target, null, ancestors);
        }

        private void CaptureMembers(object owner, MemberInfoPath parent, HashSet<object> ancestors)
        {
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
            Type type = owner.GetType();
            foreach (FieldInfo field in type.GetFields(flags))
            {
                if (field.IsInitOnly || field.IsDefined(typeof(NonSerializedAttribute)) || field.IsDefined(typeof(NoUndoAttribute)) ||
                    (!field.IsPublic && !field.IsDefined(typeof(ShowInEditorAttribute))))
                {
                    continue;
                }
                Capture(new MemberInfoPath(parent, field), field.GetValue(owner), ancestors);
            }
            foreach (PropertyInfo property in type.GetProperties(flags))
            {
                if (property.GetMethod == null || property.SetMethod == null || property.GetIndexParameters().Length != 0 ||
                    property.IsDefined(typeof(NoUndoAttribute)) ||
                    ((!property.GetMethod.IsPublic || !property.SetMethod.IsPublic) && !property.IsDefined(typeof(ShowInEditorAttribute))))
                {
                    continue;
                }
                // Actor transforms have one authoritative local value. Parent/order use a hierarchy action.
                if (owner is Actor && property.Name is nameof(Actor.Transform) or nameof(Actor.Position) or nameof(Actor.Orientation) or
                    nameof(Actor.Scale) or nameof(Actor.Rotation) or nameof(Actor.Forward) or nameof(Actor.EulerAngles) or nameof(Actor.LocalEulerAngles) or
                    nameof(Actor.LocalPosition) or nameof(Actor.LocalScale) or nameof(Actor.Parent) or nameof(Actor.OrderInParent) or nameof(Actor.LayerName))
                {
                    continue;
                }
                Capture(new MemberInfoPath(parent, property), property.GetValue(owner), ancestors);
            }
        }

        private void Capture(MemberInfoPath path, object value, HashSet<object> ancestors)
        {
            if (value == null || value is SE.Object || StoredValue.IsScalar(value))
            {
                m_Entries.Add(new Entry { Path = path, Before = new StoredValue(value) });
                return;
            }

            Type type = value.GetType();
            Entry parent = null;
            if (!type.IsValueType)
            {
                parent = new Entry { Path = path, Instance = value };
                m_Entries.Add(parent);
                if (!ancestors.Add(value))
                {
                    parent.End = m_Entries.Count;
                    return;
                }
            }

            if (value is IDictionary dictionary)
            {
                parent.Count = dictionary.Count;
                parent.Keys = dictionary.Keys.Cast<object>().ToArray();
                parent.Before = new StoredValue(dictionary);
                foreach (object key in parent.Keys)
                {
                    Capture(new MemberInfoPath(path, key), dictionary[key], ancestors);
                }
            }
            else if (value is IList list)
            {
                parent.Count = list.Count;
                // Keep an independent copy for a change of shape. Normal element edits use indexed paths.
                parent.Before = new StoredValue(list);
                for (int i = 0; i < list.Count; i++)
                {
                    Capture(new MemberInfoPath(path, i), list[i], ancestors);
                }
            }
            else
            {
                CaptureMembers(value, path, ancestors);
            }

            if (parent != null)
            {
                parent.End = m_Entries.Count;
                ancestors.Remove(value);
            }
        }

        // A reference can be mutated and then replaced within one edit. Rebuild its old
        // contents on a detached copy only when that reference actually changes.
        private StoredValue CaptureReplacedObject(int index)
        {
            Entry parent = m_Entries[index];
            StoredValue original = new StoredValue(parent.Instance);
            if (parent.End == index + 1)
            {
                return original;
            }
            object copy = original.Read();
            for (int i = index + 1; i < parent.End; i++)
            {
                Entry entry = m_Entries[i];
                if (entry.Instance != null && entry.Before == null && entry.End == i + 1)
                {
                    // An ancestor reference is already preserved by the detached copy.
                    continue;
                }
                StoredValue before = entry.Before ?? CaptureReplacedObject(i);
                entry.Path.SetValue(copy, before.Read(), parent.Path);
                if (entry.Instance != null)
                {
                    i = entry.End - 1;
                }
            }
            return new StoredValue(copy);
        }

        public List<MemberComparison> Compare()
        {
            List<MemberComparison> changes = new();
            for (int i = 0; i < m_Entries.Count; i++)
            {
                Entry entry = m_Entries[i];
                object current = entry.Path.GetValue(Target);
                StoredValue before = entry.Before;
                if (entry.Instance != null)
                {
                    bool replaced = !ReferenceEquals(entry.Instance, current);
                    if (!replaced && current is IDictionary dictionary && entry.Keys != null)
                    {
                        replaced = entry.Count != dictionary.Count || entry.Keys.Any(key => !dictionary.Contains(key));
                    }
                    else if (!replaced && current is IList list && entry.Before != null)
                    {
                        replaced = entry.Count != list.Count;
                    }
                    if (!replaced)
                    {
                        continue;
                    }

                    before ??= CaptureReplacedObject(i);
                    i = entry.End - 1;
                }
                StoredValue after = new StoredValue(current);
                if (!before.SameAs(after))
                {
                    changes.Add(new MemberComparison(entry.Path, before, after));
                }
            }
            return changes;
        }
    }

    // Keep the access steps, never the object that owned the member during recording.
    internal sealed class MemberInfoPath
    {
        private readonly MemberInfoPath m_Parent;
        private readonly MemberInfo m_Member;
        private readonly object m_Index;

        public MemberInfoPath(MemberInfoPath parent, MemberInfo member)
        {
            m_Parent = parent;
            m_Member = member;
        }

        public MemberInfoPath(MemberInfoPath parent, object index)
        {
            m_Parent = parent;
            m_Index = index;
        }

        public object GetValue(object target, MemberInfoPath root = null)
        {
            object owner = target;
            if (m_Parent != root)
            {
                owner = m_Parent.GetValue(target, root);
            }

            if (m_Member is PropertyInfo property)
            {
                return property.GetValue(owner);
            }
            if (m_Member is FieldInfo field)
            {
                return field.GetValue(owner);
            }
            if (owner is IList list)
            {
                return list[(int)m_Index];
            }
            if (owner is IDictionary dictionary && dictionary.Contains(m_Index))
            {
                return dictionary[m_Index];
            }
            throw new InvalidOperationException($"Missing collection entry {this}.");
        }

        public void SetValue(object target, object value, MemberInfoPath root = null)
        {
            object owner = target;
            if (m_Parent != root)
            {
                owner = m_Parent.GetValue(target, root);
            }

            if (m_Member is PropertyInfo property)
            {
                property.SetValue(owner, value);
            }
            else if (m_Member is FieldInfo field)
            {
                field.SetValue(owner, value);
            }
            else if (owner is IList list)
            {
                list[(int)m_Index] = value;
            }
            else if (owner is IDictionary dictionary && dictionary.Contains(m_Index))
            {
                dictionary[m_Index] = value;
            }
            else
            {
                throw new InvalidOperationException($"Missing collection entry {this}.");
            }

            // Structs are boxed copies. Native collection properties may return a copy too.
            if (m_Parent != root && (owner.GetType().IsValueType || (m_Member == null && m_Parent.m_Member is PropertyInfo)))
            {
                m_Parent.SetValue(target, owner, root);
            }
        }

        public override string ToString()
        {
            if (m_Member == null)
            {
                return $"{m_Parent}[{m_Index}]";
            }
            if (m_Parent == null)
            {
                return m_Member.Name;
            }
            return $"{m_Parent}.{m_Member.Name}";
        }
    }

    internal readonly record struct MemberComparison(MemberInfoPath Path, StoredValue Before, StoredValue After);
}
