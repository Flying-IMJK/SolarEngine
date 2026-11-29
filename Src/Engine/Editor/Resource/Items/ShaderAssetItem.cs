using System;

namespace SE.Editor
{
    /// <summary>
    /// Content item for Shader assets with a fixed icon.
    /// </summary>
    public class ShaderAssetItem : BinaryAssetItem
    {
        /// <inheritdoc />
        public ShaderAssetItem(string path, Guid id, Type typeID)
            : base(path, id, typeID, ContentItemSearchFilter.Shader)
        {
        }

        /// <inheritdoc />
        public override bool HasDefaultThumbnail => true;

        /// <inheritdoc />
        public override SpriteHandle DefaultThumbnail => EditorIcons.Shader128;
    }
}
