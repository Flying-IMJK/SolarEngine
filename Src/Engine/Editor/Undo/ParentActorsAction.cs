using System;
using System.Collections.Generic;
using System.Linq;
using SE.Editor.SceneGraph;

namespace SE.Editor
{
    internal sealed class ParentActorsAction : IUndoAction, ISceneEditAction
    {
        internal readonly record struct Entry(Guid Id, Guid Parent, int Order, Transform Local);
        private readonly Entry[] m_Before;
        private readonly Entry[] m_After;
        private readonly Guid[] m_SceneIds;

        internal static Entry[] Capture(List<Actor> actors)
        {
            return actors.Select(actor => new Entry(actor.ID, actor.Parent.ID, actor.OrderInParent, actor.LocalTransform))
                .OrderBy(entry => entry.Order).ToArray();
        }

        public ParentActorsAction(Entry[] before, List<Actor> actors, IEnumerable<Guid> scenes)
        {
            m_SceneIds = scenes.ToArray();
            m_Before = before;
            m_After = Capture(actors);
        }

        public string ActionString => "Move Actors in Hierarchy";

        public void MarkSceneEdited(SceneModule sceneModule)
        {
            foreach (Guid id in m_SceneIds)
            {
                sceneModule.MarkSceneEdited(sceneModule.GetActorNode(id) as SceneGraphNode);
            }
        }

        public void Do() => Restore(m_After);
        public void Undo() => Restore(m_Before);

        private static void Restore(Entry[] entries)
        {
            SceneModule scene = Editor.Instance.Scene;
            HashSet<Actor> parents = new();
            List<ScenesGraphNode> selection = new(entries.Length);
            foreach (Entry entry in entries)
            {
                ActorGraphNode node = scene.GetActorNode(entry.Id);
                Actor actor = node?.Actor;
                Actor parent = scene.GetActorNode(entry.Parent)?.Actor;
                if (actor?.Parent == null || parent == null)
                {
                    throw new InvalidOperationException($"Cannot restore parent {entry.Parent} for actor {entry.Id}.");
                }
                selection.Add(node);
                parents.Add(parent);
                if (actor.Parent != parent)
                {
                    // The native SetParent does not reject cycles.
                    for (Actor ancestor = parent; ancestor != null; ancestor = ancestor.Parent)
                    {
                        if (actor == ancestor)
                        {
                            throw new InvalidOperationException($"Cannot parent actor {entry.Id} to its own subtree.");
                        }
                    }
                    parents.Add(actor.Parent);
                    actor.SetParent(parent, false, false);
                }
                actor.LocalTransform = entry.Local;
            }
            // Capture sorts by target index. Move left in ascending order so each actor
            // ends at or before its slot, then move right from the last slot back.
            for (int i = 0; i < entries.Length; i++)
            {
                Actor actor = ((ActorGraphNode)selection[i]).Actor;
                if (actor.OrderInParent > entries[i].Order)
                {
                    actor.OrderInParent = entries[i].Order;
                }
            }
            for (int i = entries.Length - 1; i >= 0; i--)
            {
                ((ActorGraphNode)selection[i]).Actor.OrderInParent = entries[i].Order;
            }
            foreach (Actor parent in parents)
            {
                if (parent.ChildrenCount > 0)
                {
                    scene.GetActorNode(parent.GetChild(0))?.TreeNode.OnOrderInParentChanged();
                }
            }
            scene.Select(selection);
        }

        public void Dispose() { }
    }
}
