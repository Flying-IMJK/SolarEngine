using System;

namespace SE.Editor
{
    /// <summary>
    /// Content item for Material assets.
    /// </summary>
    public class MaterialAssetItem : BinaryAssetItem
    {
        /// <inheritdoc />
        public MaterialAssetItem(string path, Guid id, Type typeID)
            : base(path, id, typeID, ContentItemSearchFilter.Material)
        {
        }
    }
}
