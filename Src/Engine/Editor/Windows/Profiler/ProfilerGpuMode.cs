using System;
using System.Collections.Generic;
using SE.Editor.GUI;
using SE.GUI;
using CaptureInfo = SE.ProfilerCaptureInfo;
using CaptureState = SE.ProfilerCaptureState;
using CaptureResult = SE.ProfilerCaptureResult;
using GpuFrame = SE.ProfilerGpuFrame;
using GpuEvent = SE.ProfilerGpuEvent;
using GpuViewInfo = SE.ProfilerGpuViewInfo;

namespace SE.Editor
{
    /// <summary>GPU frame snapshots, event hierarchy and drawing statistics.</summary>
    public sealed class ProfilerGpuMode : ProfilerMode
    {
        private GpuFrame[] m_GpuFrames = Array.Empty<GpuFrame>();
        private GpuEvent[] m_GpuEvents = Array.Empty<GpuEvent>();
        private Dictionary<int, string> m_GpuText = new Dictionary<int, string>();
        private readonly HashSet<int> m_CollapsedGpu = new HashSet<int>();
        private ulong m_GpuFrameId = ulong.MaxValue;
        private int m_FirstGpuFrame;
        private readonly List<int> m_VisibleGpuEvents = new List<int>();
        public int VisibleGpuEventCount => m_VisibleGpuEvents.Count;
        public int GpuLayoutVersion { get; private set; }
        public int GetVisibleGpuEvent(int row) => m_VisibleGpuEvents[row];

        private void RebuildGpuRows()
        {
            m_VisibleGpuEvents.Clear();
            int hiddenDepth = -1;
            for (int i = 0; i < m_GpuEvents.Length; i++)
            {
                int depth = m_GpuEvents[i].Depth;
                if (hiddenDepth >= 0 && depth > hiddenDepth)
                    continue;
                hiddenDepth = -1;
                m_VisibleGpuEvents.Add(i);
                if (m_CollapsedGpu.Contains(i))
                    hiddenDepth = depth;
            }
            GpuLayoutVersion++;
        }
        public GpuViewInfo GpuView { get; private set; }
        public ReadOnlySpan<GpuFrame> GpuFrames => m_GpuFrames;
        public ReadOnlySpan<GpuEvent> GpuEvents => m_GpuEvents;
        public int SelectedGpuEvent { get; private set; } = -1;
        public string GpuEventDetails { get; private set; } = "Select a GPU event to inspect it.";
        public CaptureResult SelectGpuFrame(ulong frameId)
        {
            if (Profiler.ActiveMode != this || (Profiler.Info.State != CaptureState.Capturing && Profiler.Info.State != CaptureState.Stopped))
                return CaptureResult.NotReady;
            Profiler.Pause();
            m_GpuFrameId = frameId;
            Dirty = true;
            Profiler.RefreshView();
            return ViewResult;
        }

        public void BrowseGpuFrame(bool newer)
        {
            int next = GpuView.SelectedIndex + (newer ? 1 : -1);
            if (next >= 0 && next < m_GpuFrames.Length)
                SelectGpuFrame(m_GpuFrames[next].FrameId);
        }

        private void BrowseGpuPage(bool newer)
        {
            int index = m_FirstGpuFrame - 1;
            if (newer)
            {
                index = m_FirstGpuFrame + ProfilerModule.MaxViewFrames;
            }
            if (index >= 0 && index < m_GpuFrames.Length)
            {
                SelectGpuFrame(m_GpuFrames[index].FrameId);
            }
        }

        public string GetGpuText(int offset) => m_GpuText.TryGetValue(offset, out string text) ? text : string.Empty;
        public bool IsGpuEventCollapsed(int index) => m_CollapsedGpu.Contains(index);

        public void ToggleGpuEvent(ulong snapshotId, int index)
        {
            if (snapshotId != GpuView.SnapshotId || index < 0 || index >= m_GpuEvents.Length)
                return;
            if (!m_CollapsedGpu.Remove(index))
                m_CollapsedGpu.Add(index);
            RebuildGpuRows();
            Profiler.NotifyChanged();
        }

        public CaptureResult SelectGpuEvent(ulong snapshotId, int index)
        {
            if (snapshotId == 0 || snapshotId != GpuView.SnapshotId)
                return CaptureResult.InvalidSnapshot;
            if (index < 0 || index >= m_GpuEvents.Length)
                return CaptureResult.InvalidRange;
            Profiler.Pause();
            SelectedGpuEvent = index;
            GpuEventDetails = DescribeGpuEvent(index);
            Profiler.NotifyChanged();
            return CaptureResult.Ok;
        }

        public string DescribeGpuEvent(int index)
        {
            if (index < 0 || index >= m_GpuEvents.Length)
                return string.Empty;
            GpuEvent item = m_GpuEvents[index];
            string text = $"{GetGpuText(item.NameOffset)}\nEngine frame: {GpuView.SelectedFrameId}\nSnapshot: {GpuView.SnapshotId}    Event: {index}\nDepth: {item.Depth}    Parent: {item.ParentIndex}\n";
            text += item.TimingValid != 0 ? $"GPU duration: {item.DurationMs:0.##} ms\n" : "GPU duration unavailable.\n";
            text += item.ParentPercent >= 0 ? $"Parent duration ratio: {item.ParentPercent:0.##}%\n" : "Parent duration ratio unavailable.\n";
            if (item.Complete == 0)
                text += "Event did not finish normally; a forced query end is not its measured scope end.\n";
            text += item.StatsValid != 0 ? $"Draw calls: {item.DrawCalls}\nDispatch calls: {item.DispatchCalls}\nVertices: {item.Vertices}\nTriangles: {item.Triangles}\nPipeline changes: {item.PipelineStateChanges}\n" :
                "Drawing statistics unavailable for this incomplete event.\n";
            return text + "Durations have no absolute execution positions here. GPU frame IDs retain their engine identity independently of CPU sample indices.";
        }

        public ProfilerGpuMode(ProfilerModule profiler) : base(profiler)
        {
        }

        public override string Title => "GPU";
        public override bool HasSnapshot => GpuView.SnapshotId != 0;
        internal override bool IsFinal => base.IsFinal && Profiler.Info.GpuPending == 0;

        internal override void Freeze()
        {
            if (HasSnapshot)
            {
                m_GpuFrameId = GpuView.SelectedFrameId;
                Dirty = false;
            }
        }

        internal override void ShowLatest()
        {
            m_GpuFrameId = ulong.MaxValue;
            Dirty = true;
        }

        internal override void Reset()
        {
            GpuView = default;
            m_FirstGpuFrame = 0;
            m_GpuFrames = Array.Empty<GpuFrame>();
            m_GpuEvents = Array.Empty<GpuEvent>();
            m_GpuText.Clear();
            m_VisibleGpuEvents.Clear();
            GpuLayoutVersion++;
            SelectedGpuEvent = -1;
            GpuEventDetails = "Select a GPU event to inspect it.";
            m_CollapsedGpu.Clear();
            m_GpuFrameId = ulong.MaxValue;
            Dirty = true;
            ViewResult = CaptureResult.Ok;
        }

        internal override CaptureResult Query(out CaptureInfo info)
        {
            CaptureResult result = Profiling.RefreshGpuView(Profiler.Info.SessionId, Profiler.IsLive ? ulong.MaxValue : m_GpuFrameId,
                out info, out GpuViewInfo view, out GpuFrame[] frames, out GpuEvent[] events, out byte[] text);
            if (result != CaptureResult.Ok)
            {
                return result;
            }
            Dictionary<int, string> strings = DecodeText(text);
            bool sameFrame = HasSnapshot && GpuView.SelectedFrameId == view.SelectedFrameId;
            int selected = sameFrame ? SelectedGpuEvent : -1;
            frames ??= Array.Empty<GpuFrame>();
            int latest = Math.Max(0, frames.Length - ProfilerModule.MaxViewFrames);
            if (Profiler.IsLive || m_GpuFrameId == ulong.MaxValue || m_GpuFrames.Length == 0)
            {
                m_FirstGpuFrame = latest;
            }
            else
            {
                // Keep the page anchored to an engine frame as older samples leave the history.
                ulong firstId = m_GpuFrames[m_FirstGpuFrame].FrameId;
                int first = Math.Min(m_FirstGpuFrame, latest);
                while (first > 0 && frames[first].FrameId > firstId)
                {
                    first--;
                }
                if (view.SelectedIndex < first)
                {
                    first = Math.Min(view.SelectedIndex, first - ProfilerModule.MaxViewFrames);
                }
                else if (view.SelectedIndex >= first + ProfilerModule.MaxViewFrames)
                {
                    first = view.SelectedIndex;
                }
                m_FirstGpuFrame = Math.Clamp(first, 0, latest);
            }
            GpuView = view;
            m_GpuFrames = frames;
            m_GpuEvents = events ?? Array.Empty<GpuEvent>();
            m_GpuText = strings;
            if (!sameFrame)
            {
                m_CollapsedGpu.Clear();
            }
            RebuildGpuRows();
            SelectedGpuEvent = selected >= 0 && selected < m_GpuEvents.Length ? selected : -1;
            GpuEventDetails = SelectedGpuEvent >= 0 ? DescribeGpuEvent(SelectedGpuEvent) : "Select a GPU event to inspect it.";
            if (!Profiler.IsLive || (info.State == CaptureState.Stopped && info.GpuPending == 0))
            {
                Freeze();
            }
            return result;
        }

        private FrameOverview m_Overview;
        private Button m_GpuOlder;
        private Button m_GpuNewer;
        private Button m_GpuFrame;
        private Button m_GpuPrevious;
        private Button m_GpuNext;
        private ProfilerGpuHierarchy m_Hierarchy;

        protected override void CreateControls()
        {
            m_Overview = m_Content.AddChild(new FrameOverview(this));
            m_GpuOlder = m_Overview.AddChild(new Button { Text = "<<", TooltipText = "Previous GPU page" });
            m_GpuOlder.Clicked += () => BrowseGpuPage(false);
            m_GpuPrevious = m_Overview.AddChild(new Button { Text = "<", TooltipText = "Previous GPU engine frame" });
            m_GpuPrevious.Clicked += () => BrowseGpuFrame(false);
            m_GpuFrame = m_Overview.AddChild(new Button { Text = "GPU engine frame" });
            m_GpuFrame.Clicked += () => ShowGpuFrames(Math.Max(0, GpuView.SelectedIndex) / 64 * 64);
            m_GpuNext = m_Overview.AddChild(new Button { Text = ">", TooltipText = "Next GPU engine frame" });
            m_GpuNext.Clicked += () => BrowseGpuFrame(true);
            m_GpuNewer = m_Overview.AddChild(new Button { Text = ">>", TooltipText = "Next GPU page" });
            m_GpuNewer.Clicked += () => BrowseGpuPage(true);
        }

        protected override void UpdateControls()
        {
            if (m_Hierarchy == null)
            {
                m_Hierarchy = m_Split.Panel1.AddChild(new ProfilerGpuHierarchy(this));
            }
            m_GpuOlder.Enabled = m_FirstGpuFrame > 0;
            m_GpuNewer.Enabled = m_FirstGpuFrame + ProfilerModule.MaxViewFrames < GpuFrames.Length;
            m_GpuFrame.Enabled = GpuFrames.Length > 0;
            m_GpuFrame.Text = HasSnapshot && GpuView.SelectedIndex >= 0 ? $"GPU engine frame: {GpuView.SelectedFrameId}" : "GPU engine frame: none";
            m_GpuPrevious.Enabled = GpuView.SelectedIndex > 0;
            m_GpuNext.Enabled = HasSnapshot && GpuView.SelectedIndex >= 0 && GpuView.SelectedIndex + 1 < GpuFrames.Length;
            string frameStatus = "No GPU frame has been admitted to this session.";
            int selected = GpuView.SelectedIndex;
            if (HasSnapshot && selected >= 0 && selected < GpuFrames.Length)
            {
                GpuFrame frame = GpuFrames[selected];
                frameStatus = $"GPU frame {frame.FrameId}: {frame.State}    {DescribeTiming(frame)}    Events: {frame.EventCount}";
                if (frame.ResolvedAtFrame != 0)
                {
                    frameStatus += $"    First resolved at frame {frame.ResolvedAtFrame} (+{frame.ResolvedAtFrame - frame.FrameId})";
                }
                frameStatus += frame.PresentAvailable != 0 ? $"\nCPU Present/flush segment: {frame.PresentMs:0.##} ms (not GPU time)" :
                    "\nCPU Present/flush segment unavailable.";
            }
            m_Status.Text = frameStatus + $"\nSnapshot: {GpuView.SnapshotId}    Background GPU pending: {Profiler.Info.GpuPending}. No inferred CPU/GPU frame mapping.";
            m_EventDetails.Text = GpuEventDetails;
        }

        private static string DescribeTiming(GpuFrame frame)
        {
            if (frame.FrameTimingValid != 0)
            {
                return $"GPU: {frame.FrameTimeMs:0.###} ms";
            }
            if (frame.State == ProfilerGpuFrameState.Pending)
            {
                return "GPU: pending";
            }
            return "GPU: unavailable";
        }

        protected override float LayoutControls(float width)
        {
            m_Overview.SetBounds(8, 4, width, Math.Clamp(m_Content.Height * 0.35f, 100, 180));
            float buttonWidth = MathF.Min(28, width / 4);
            m_GpuOlder.SetBounds(0, 2, buttonWidth, 20);
            m_GpuPrevious.SetBounds(buttonWidth, 2, buttonWidth, 20);
            m_GpuNext.SetBounds(width - buttonWidth * 2, 2, buttonWidth, 20);
            m_GpuNewer.SetBounds(width - buttonWidth, 2, buttonWidth, 20);
            float frameWidth = MathF.Min(200, width - 4 * buttonWidth);
            m_GpuFrame.SetBounds((width - frameWidth) * 0.5f, 2, frameWidth, 20);
            return m_Overview.Bottom + 4;
        }

        protected override void LayoutContent()
        {
            if (m_Hierarchy == null || m_EventDetails == null)
            {
                return;
            }
            float width = MathF.Max(ProfilerGpuHierarchy.MinimumWidth, m_Split.Panel1.GetDesireClientArea().Width);
            m_Hierarchy.SetBounds(0, 0, width, m_Hierarchy.RequiredHeight);
        }

        private void ShowGpuFrames(int first)
        {
            ContextMenu menu = new ContextMenu();
            ReadOnlySpan<GpuFrame> frames = GpuFrames;
            menu.AddButton($"GPU frames {first} - {Math.Min(first + 64, frames.Length)} of {frames.Length}").Enabled = false;
            if (first > 0)
                menu.AddButton("Previous page", () => ShowGpuFrames(Math.Max(0, first - 64)));
            if (first + 64 < frames.Length)
                menu.AddButton("Next page", () => ShowGpuFrames(first + 64));
            for (int i = first; i < Math.Min(first + 64, frames.Length); i++)
            {
                ulong id = frames[i].FrameId;
                menu.AddButton($"Frame {id} ({frames[i].State})", () => SelectGpuFrame(id));
            }
            menu.Show(m_GpuFrame, new Float2(0, m_GpuFrame.Height));
        }

        private sealed class FrameOverview : ContainerControl
        {
            private readonly ProfilerGpuMode m_Profiler;
            private int m_Hover = -1;
            private bool m_Dragging;

            public FrameOverview(ProfilerGpuMode profiler)
            {
                m_Profiler = profiler;
            }

            private Rectangle Plot => new Rectangle(4, 28, MathF.Max(1, Width - 8), MathF.Max(1, Height - 44));

            private ReadOnlySpan<GpuFrame> Frames
            {
                get
                {
                    int first = m_Profiler.m_FirstGpuFrame;
                    int count = Math.Min(ProfilerModule.MaxViewFrames, m_Profiler.GpuFrames.Length - first);
                    return m_Profiler.GpuFrames.Slice(first, count);
                }
            }

            public override void DrawSelf()
            {
                base.DrawSelf();
                Style style = Style.Current;
                Rectangle plot = Plot;
                Render2D.FillRectangle(new Rectangle(Float2.Zero, Size), style.LightBackground);
                ReadOnlySpan<GpuFrame> frames = Frames;
                if (frames.IsEmpty)
                {
                    Render2D.RenderText(style.FontMedium, "No GPU frames in this view", plot, style.TextColor);
                    return;
                }

                float maximum = -1;
                foreach (GpuFrame frame in frames)
                {
                    if (frame.FrameTimingValid != 0)
                    {
                        maximum = MathF.Max(maximum, frame.FrameTimeMs);
                    }
                }
                Rectangle scale = new Rectangle(60, 2, MathF.Max(0, m_Profiler.m_GpuFrame.X - 64), 20);
                if (scale.Width > 0)
                {
                    string label = "GPU: --";
                    if (maximum >= 0)
                    {
                        label = $"Max {maximum:0.###} ms";
                    }
                    Render2D.PushClip(scale);
                    Render2D.RenderText(style.FontMedium, label, scale, style.TextColor);
                    Render2D.PopClip();
                }

                // Leave a separate strip for unavailable timings inside the selectable area.
                float baseline = plot.Bottom - 5;
                float step = plot.Width / frames.Length;
                float width = MathF.Min(step, MathF.Max(1, step - 1));
                for (int i = 0; i < frames.Length; i++)
                {
                    GpuFrame frame = frames[i];
                    float x = plot.X + i * step;
                    Color color = style.Foreground;
                    if (frame.FrameId == m_Profiler.GpuView.SelectedFrameId)
                    {
                        Render2D.FillRectangle(new Rectangle(x, plot.Y, step, plot.Height), style.BackgroundSelected);
                        color = style.BorderSelected;
                    }
                    else if (i == m_Hover)
                    {
                        Render2D.FillRectangle(new Rectangle(x, plot.Y, step, plot.Height), style.BackgroundHighlighted);
                    }

                    if (frame.FrameTimingValid != 0)
                    {
                        float height = MathF.Max(1, frame.FrameTimeMs / MathF.Max(0.001f, maximum) * (baseline - plot.Y));
                        Render2D.FillRectangle(new Rectangle(x, baseline - height, width, height), color);
                    }
                    else if (frame.State == ProfilerGpuFrameState.Pending)
                    {
                        Render2D.FillRectangle(new Rectangle(x, plot.Y, width, 3), style.ProgressNormal);
                    }
                    else
                    {
                        Render2D.FillRectangle(new Rectangle(x, plot.Bottom - 3, width, 3), style.ForegroundGrey);
                    }
                }

                string footer = $"{frames[0].FrameId} - {frames[frames.Length - 1].FrameId}    Click / drag to select";
                if (m_Hover >= 0 && m_Hover < frames.Length)
                {
                    GpuFrame frame = frames[m_Hover];
                    footer = $"Frame {frame.FrameId}    {DescribeTiming(frame)}    Events: {frame.EventCount}    {frame.State}";
                }
                Rectangle caption = new Rectangle(4, Height - 16, plot.Width, 16);
                Render2D.PushClip(caption);
                Render2D.RenderText(style.FontMedium, footer, caption, style.TextColor);
                Render2D.PopClip();
            }

            private int FrameAt(Float2 location)
            {
                Rectangle plot = Plot;
                int count = Frames.Length;
                if (count == 0 || (!m_Dragging && !plot.Contains(location)))
                {
                    return -1;
                }
                return Math.Clamp((int)((location.X - plot.X) / plot.Width * count), 0, count - 1);
            }

            public override bool OnMouseDown(Float2 location, MouseButton button)
            {
                int index = FrameAt(location);
                if (button == MouseButton.Left && index >= 0)
                {
                    Focus();
                    m_Hover = index;
                    m_Dragging = true;
                    StartMouseCapture();
                    m_Profiler.SelectGpuFrame(Frames[index].FrameId);
                    return true;
                }
                return base.OnMouseDown(location, button);
            }

            public override void OnMouseEnter(Float2 location)
            {
                m_Hover = FrameAt(location);
                base.OnMouseEnter(location);
            }

            public override void OnMouseMove(Float2 location)
            {
                int previous = m_Hover;
                m_Hover = FrameAt(location);
                if (m_Dragging && m_Hover >= 0 && m_Hover != previous)
                {
                    ulong id = Frames[m_Hover].FrameId;
                    if (id != m_Profiler.GpuView.SelectedFrameId)
                    {
                        m_Profiler.SelectGpuFrame(id);
                    }
                }
                base.OnMouseMove(location);
            }

            public override void OnMouseLeave()
            {
                m_Hover = -1;
                base.OnMouseLeave();
            }

            public override bool OnMouseUp(Float2 location, MouseButton button)
            {
                if (button == MouseButton.Left && m_Dragging)
                {
                    int index = FrameAt(location);
                    EndMouseCapture();
                    if (index >= 0 && index != m_Hover)
                    {
                        m_Profiler.SelectGpuFrame(Frames[index].FrameId);
                    }
                    m_Hover = FrameAt(location);
                    return true;
                }
                return base.OnMouseUp(location, button);
            }

            public override void OnEndMouseCapture()
            {
                m_Dragging = false;
                base.OnEndMouseCapture();
            }

            public override bool OnMouseWheel(Float2 location, float delta)
            {
                if (!m_Dragging && !Frames.IsEmpty && delta != 0)
                {
                    m_Profiler.BrowseGpuPage(delta < 0);
                    return true;
                }
                return base.OnMouseWheel(location, delta);
            }
        }
    }
}
