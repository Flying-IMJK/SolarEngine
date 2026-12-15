#nullable disable annotations

using System;
using System.Text;

namespace SE.Editor
{
    /// <summary>
    /// Implementation of <see cref="BinaryAssetItem"/> for <see cref="TextureBase"/> assets.
    /// </summary>
    /// <seealso cref="FlaxEditor.Content.BinaryAssetItem" />
    public class TextureAssetItem : BinaryAssetItem
    {
        /// <inheritdoc />
        public TextureAssetItem(string path, Guid id, Type typeID)
            : base(path, id, typeID, ContentItemSearchFilter.Texture)
        {
        }

        /// <inheritdoc />
        protected override void OnBuildTooltipText(StringBuilder sb)
        {
            base.OnBuildTooltipText(sb);

            if (AssetContent.GetAsset(Id) is TextureBase asset && asset.IsLoaded())
            {
                sb.Append("Size: ").Append(asset.Width()).Append('x').Append(asset.Height()).AppendLine();
            }
        }
    }
}
