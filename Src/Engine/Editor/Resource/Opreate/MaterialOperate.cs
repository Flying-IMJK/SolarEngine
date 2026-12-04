using System;
using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    public sealed class MaterialOperate : BinaryAssetOperate
    {
        private MaterialPreview m_Preview;

        public override string Name => "Material";
        public override string FileExtension => "sge";
        public override bool HasCustomCreate => true;
        public override Type AssetTypeId => typeof(Material);
        public override bool IsProxyFor(Type typeId) => typeId == typeof(Material) || typeId == typeof(MaterialInstance);
        public override Color AccentColor => Color.FromRGB(0xDDAA33);
        public override bool CanCreate(ContentFolder targetLocation) => targetLocation.CanHaveAssets;

        public override AssetItem ConstructItem(string path, Type typeId, Guid id)
        {
            return new MaterialAssetItem(path, id, typeId);
        }

        public override void Create(string outputPath, object argument = null)
        {
            if (argument is Guid parentMaterialID)
            {
                new MaterialInstanceCreateDialog(outputPath, parentMaterialID).Show(Editor.Instance.MainWindow);
            }
            else
            {
                new MaterialCreateDialog(outputPath).Show(Editor.Instance.MainWindow);
            }
        }

        public override void Open(ContentItem item)
        {
            if (item is not AssetItem asset)
            {
                return;
            }
            Editor editor = Editor.Instance;
            foreach (EditorWindow window in editor.Windows.Windows)
            {
                if (window.IsEditingItem(item))
                {
                    window.FocusOrShow();
                    return;
                }
            }
            new MaterialWindow(editor, asset).Show(DockState.DockFill, editor.Windows.EditScene);
        }

        public override void OnThumbnailDrawPrepare(ThumbnailRequest request)
        {
            if (m_Preview == null)
            {
                m_Preview = new MaterialPreview
                {
                    AnchorPreset = AnchorPresets.StretchAll,
                    Offsets = Margin.Zero,
                    UseAutomaticTaskManagement = false,
                    CustomResolution = new Int2(PreviewsCache.AssetIconSize, PreviewsCache.AssetIconSize),
                };
                SceneRenderTask task = m_Preview.GetTask();
                RenderView view = task.View;
                view.IsSingleFrame = true;
                task.View = view;
            }
        }

        public override bool CanDrawThumbnail(ThumbnailRequest request) => m_Preview.CanPreview((MaterialBase)request.asset);

        public override void OnThumbnailDrawBegin(ThumbnailRequest request, ContainerControl guiRoot, GPUContext context)
        {
            m_Preview.Material = (MaterialBase)request.asset;
            m_Preview.Parent = guiRoot;
            if (m_Preview.Material.Info().Domain == MaterialDomain.Surface)
            {
                m_Preview.SyncBackbufferSize();
                m_Preview.ResetCamera();
                m_Preview.GetTask().OnRender();
            }
        }

        public override void OnThumbnailDrawEnd(ThumbnailRequest request, ContainerControl guiRoot)
        {
            m_Preview.Material = null;
            m_Preview.Parent = null;
        }

        public override void OnThumbnailDrawCleanup(ThumbnailRequest request)
        {
            if (m_Preview != null && m_Preview.Material == request.asset)
            {
                m_Preview.Material = null;
                m_Preview.Parent = null;
            }
        }

        public override void Dispose()
        {
            if (m_Preview != null)
            {
                m_Preview.Material = null;
                m_Preview.Parent = null;
                m_Preview.Dispose();
                m_Preview = null;
            }
            base.Dispose();
        }
    }
}
