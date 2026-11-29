
namespace SE.Editor
{
    /// <summary>
    /// Asset import entry.
    /// </summary>
    public class AssetImportEntry : ImportFileEntry
    {
        /// <inheritdoc />
        public AssetImportEntry(ref Request request) : base(ref request)
        {
        }

        /// <inheritdoc />
        public override bool Import()
        {
            // Native importing reports success; the editor queue reports failure.
            return !AssetsImporting.Import(SourceUrl, ResultUrl, System.IntPtr.Zero);
        }
    }
}
