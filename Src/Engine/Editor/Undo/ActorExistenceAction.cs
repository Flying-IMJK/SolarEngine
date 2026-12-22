using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using SE.Editor.SceneGraph;

namespace SE.Editor
{
    internal sealed class SelectionChangeAction : IUndoAction
    {
        private readonly Guid[] m_Before;
        private readonly Guid[] m_After;

        public SelectionChangeAction(IEnumerable<ScenesGraphNode> before, IEnumerable<ScenesGraphNode> after)
        {
            m_Before = before.Select(node => node.ID).ToArray();
            m_After = after.Select(node => node.ID).ToArray();
        }

        public string ActionString => "Change selection";
        public void Do() => Select(m_After);
        public void Undo() => Select(m_Before);

        private static void Select(Guid[] ids)
        {
            SceneModule scene = Editor.Instance.Scene;
            List<ScenesGraphNode> nodes = new();
            foreach (Guid id in ids)
            {
                ScenesGraphNode node = scene.SceneGraph.FindNode(id);
                if (node != null && !node.IsDisposed)
                {
                    nodes.Add(node);
                }
            }
            scene.Select(nodes);
        }

        public void Dispose() { }
    }

    internal class ActorExistenceAction : IUndoAction, ISceneEditAction
    {
        private readonly Guid[] m_SceneIds;
        private readonly bool m_Created;
        private readonly Guid[] m_Ids;
        private readonly (Guid Id, Guid Parent, int Order)[] m_Roots;
        private readonly List<(Guid Id, Guid Prefab, Guid Object)> m_Links = new();
        private readonly List<(Guid Owner, MemberInfo Member, Guid Target)> m_References = new();
        private byte[] m_Data;
        public string ActionString { get; }

        public ActorExistenceAction(List<ActorGraphNode> roots, bool created, string name)
        {
            ActionString = name;
            m_Created = created;
            HashSet<Guid> scenes = roots.Select(node => node.ParentScene.ID).ToHashSet();
            List<Actor> actors = roots.Select(node => node.Actor).ToList();
            m_Roots = actors.Select(actor => (actor.ID, actor.Parent.ID, actor.OrderInParent)).OrderBy(entry => entry.OrderInParent).ToArray();
            for (int i = 0; i < actors.Count; i++)
            {
                Actor actor = actors[i];
                for (int j = 0; j < actor.ChildrenCount; j++)
                {
                    actors.Add(actor.GetChild(j));
                }
            }
            m_Ids = actors.Select(actor => actor.ID).ToArray();
            foreach (Actor actor in actors)
            {
                if (actor.HasPrefabLink)
                {
                    m_Links.Add((actor.ID, actor.PrefabID, actor.PrefabObjectID));
                }
            }
            // The native hierarchy handles parent links. Preserve other editable actor
            // references crossing the subtree, including references from other scenes.
            HashSet<Guid> ids = new(m_Ids);
            Dictionary<Type, MemberInfo[]> members = new();
            Stack<Actor> pending = new();
            for (int i = 0; i < Level.ScenesCount; i++)
            {
                pending.Push(Level.GetScene(i));
            }
            while (pending.Count > 0)
            {
                Actor actor = pending.Pop();
                for (int i = 0; i < actor.ChildrenCount; i++)
                {
                    pending.Push(actor.GetChild(i));
                }
                Type type = actor.GetType();
                if (!members.TryGetValue(type, out MemberInfo[] references))
                {
                    references = type.GetMembers(BindingFlags.Public | BindingFlags.Instance).Where(member =>
                        member.Name != nameof(Actor.Parent) &&
                        ((member is PropertyInfo p && p.CanRead && p.CanWrite && p.GetIndexParameters().Length == 0 &&
                          typeof(Actor).IsAssignableFrom(p.PropertyType)) ||
                         (member is FieldInfo field && !field.IsInitOnly && typeof(Actor).IsAssignableFrom(field.FieldType)))).ToArray();
                    members.Add(type, references);
                }
                foreach (MemberInfo member in references)
                {
                    object value;
                    if (member is PropertyInfo property)
                    {
                        value = property.GetValue(actor);
                    }
                    else
                    {
                        value = ((FieldInfo)member).GetValue(actor);
                    }
                    if (value is Actor target && (ids.Contains(actor.ID) || ids.Contains(target.ID)))
                    {
                        m_References.Add((actor.ID, member, target.ID));
                        if (!ids.Contains(actor.ID) && actor.Scene != null)
                        {
                            scenes.Add(actor.Scene.ID);
                        }
                    }
                }
            }
            m_SceneIds = scenes.ToArray();
            m_Data = Actor.ToBytes(actors.ToArray());
            if (m_Data == null || m_Data.Length == 0)
            {
                throw new InvalidOperationException($"Cannot snapshot {name}. No actors were deleted.");
            }
        }

        public void MarkSceneEdited(SceneModule sceneModule)
        {
            foreach (Guid id in m_SceneIds)
            {
                sceneModule.MarkSceneEdited(sceneModule.GetActorNode(id) as SceneGraphNode);
            }
        }

        public void Do()
        {
            if (m_Created)
            {
                Create();
            }
            else
            {
                Delete();
            }
        }

        public void Undo()
        {
            if (m_Created)
            {
                Delete();
            }
            else
            {
                Create();
            }
        }

        private void Create()
        {
            SceneModule scene = Editor.Instance.Scene;
            // FromBytes falls back to the first loaded scene when a paste parent is missing.
            foreach ((Guid Id, Guid Parent, int Order) root in m_Roots)
            {
                if (scene.GetActorNode(root.Parent) == null)
                {
                    throw new InvalidOperationException($"Cannot restore parent for {root.Id}");
                }
            }
            Actor[] actors = Actor.FromBytes(m_Data, m_Ids);
            if (actors == null || actors.Length == 0)
            {
                throw new InvalidOperationException($"Cannot restore actors for {ActionString}.");
            }
            foreach ((Guid id, Guid prefab, Guid prefabObject) in m_Links)
            {
                scene.GetActorNode(id).Actor.LinkPrefab(prefab, prefabObject);
            }
            foreach ((Guid Id, Guid Parent, int Order) root in m_Roots)
            {
                scene.GetActorNode(root.Id).Actor.OrderInParent = root.Order;
            }
            foreach ((Guid ownerId, MemberInfo member, Guid targetId) in m_References)
            {
                Actor owner = scene.GetActorNode(ownerId).Actor;
                Actor target = scene.GetActorNode(targetId).Actor;
                if (member is PropertyInfo property)
                {
                    property.SetValue(owner, target);
                }
                else
                {
                    ((FieldInfo)member).SetValue(owner, target);
                }
            }
        }

        private void Delete()
        {
            foreach ((Guid Id, Guid Parent, int Order) root in m_Roots)
            {
                // Level.DeleteActor returns true on error.
                Actor actor = Editor.Instance.Scene.GetActorNode(root.Id)?.Actor;
                if (actor == null || Level.DeleteActor(actor))
                {
                    throw new InvalidOperationException($"Cannot delete {root.Id}");
                }
            }
        }

        public void Dispose() => m_Data = null;
    }

    // Capture after name collision resolution. Replaying the same bytes keeps the first ID mapping.
    internal sealed class PasteActorsAction : ActorExistenceAction
    {
        public PasteActorsAction(List<ActorGraphNode> roots, string name) : base(roots, true, name) { }
    }
}
