#nullable disable annotations

using System;
using System.Text;

namespace SE.Editor
{
    /// <summary>
    /// Implementation of <see cref="BinaryAssetItem"/> for <see cref="Model"/> assets.
    /// </summary>
    public class ModelAssetlItem : BinaryAssetItem
    {
        /// <inheritdoc />
        public ModelAssetlItem(string path, Guid id, Type typeID): base(path, id, typeID, ContentItemSearchFilter.Model)
        {
        }

        /// <inheritdoc />
        public override bool OnEditorDrag(object context)
        {
            return true;
        }

        /// <inheritdoc />
        public override Actor OnEditorDrop(object context)
        {
            StaticModel model = new StaticModel();
            // model.Model = AssetContent.LoadAsync<Model>(Id);
            return model;
        }

        /// <inheritdoc />
        protected override void OnBuildTooltipText(StringBuilder sb)
        {
            base.OnBuildTooltipText(sb);

            if (AssetContent.GetAsset(Id) is not Model asset || !asset.IsLoaded())
            {
                return;
            }

            int lods = asset.GetLODsCount();
            sb.Append("LODs: ").Append(lods).AppendLine();
            // LOD 0 is available only when all levels have finished streaming.
            if (lods > 0 && asset.LoadedLODs == lods)
            {
                asset.GetMeshes(out MeshBase[] meshes, 0);
                if (meshes == null)
                {
                    return;
                }
                int triangles = 0;
                int vertices = 0;
                foreach (MeshBase mesh in meshes)
                {
                    triangles += mesh.TriangleCount;
                    vertices += mesh.VertexCount;
                }
                sb.Append("LOD 0 Triangles: ").Append(triangles).AppendLine();
                sb.Append("LOD 0 Vertices: ").Append(vertices).AppendLine();
            }
        }
    }
}
