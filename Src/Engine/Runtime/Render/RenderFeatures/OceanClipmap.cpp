#include <Runtime/Render/RenderFeatures/OceanClipmap.h>

#include <Runtime/Graphics/Base/GPUBuffer.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Level/Actors/Ocean.h>
#include <Runtime/Render/Assets/Geometry/MeshDataLayout.h>
#include <Runtime/Render/Assets/Geometry/StaticMeshVertexFactory.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Render/RenderPass/WaterPass.h>
#include <Runtime/Render/Utils/RenderUtils.h>

namespace SE
{
    void OceanClipmap::Release()
    {
        for (auto& grid : m_Grids)
            grid.Release();
    }

    void OceanClipmap::Grid::Release()
    {
        DeleteObjectSafe(Positions);
        DeleteObjectSafe(Attributes);
        DeleteObjectSafe(Indices);
    }

    template<typename Index>
    bool OceanClipmap::Grid::Init(int32 cells)
    {
        const int32 side = cells + 1;
        List<Float3> positions;
        List<VB1ElementType> attributes;
        positions.Resize(side * side);
        attributes.Resize(positions.Count());
        VB1ElementType frame = {};
        RenderUtils::CalculateTangentFrame(frame.Normal, frame.Tangent, Float3::UnitY, Float3::UnitX);
        for (int32 z = 0; z < side; ++z)
        {
            for (int32 x = 0; x < side; ++x)
            {
                const int32 index = z * side + x;
                positions[index]  = Float3(x - cells / 2, 0, z - cells / 2);
                attributes[index] = frame;
            }
        }

        // The finer center can be offset by zero or one coarse cell on each axis.
        // Store the solid grid followed by all four matching cutouts in a single IB.
        List<Index> indices;
        indices.EnsureCapacity(cells * cells * 6 * 4);
        for (int32 variant = -1; variant < 4; ++variant)
        {
            const int32 left = cells / 4 + (variant & 1);
            const int32 top  = cells / 4 + ((variant >> 1) & 1);
            for (int32 z = 0; z < cells; ++z)
            {
                for (int32 x = 0; x < cells; ++x)
                {
                    if (variant >= 0 && x >= left && x < left + cells / 2 && z >= top && z < top + cells / 2)
                        continue;
                    const Index i = static_cast<Index>(z * side + x);
                    indices.Add(i);
                    indices.Add(i + side);
                    indices.Add(i + 1);
                    indices.Add(i + 1);
                    indices.Add(i + side);
                    indices.Add(i + side + 1);
                }
            }
        }

        auto device  = GPUDevice::instance;
        Positions  = device->CreateBuffer(SE_TEXT("Ocean.Positions"));
        Attributes = device->CreateBuffer(SE_TEXT("Ocean.Attributes"));
        Indices    = device->CreateBuffer(SE_TEXT("Ocean.Indices"));
        if (!Positions || !Attributes || !Indices ||
            !Positions->Init(StaticMeshVertexFactory::CreateVertexBufferDescription(StaticMeshVertexStream::Position, positions.Count(), positions.Get())) ||
            !Attributes->Init(StaticMeshVertexFactory::CreateVertexBufferDescription(StaticMeshVertexStream::Attributes, attributes.Count(), attributes.Get())) ||
            !Indices->Init(GPUBufferDescription::Index(sizeof(Index), indices.Count(), indices.Get())))
        {
            LOG_ERROR("Render", "Cannot create ocean clipmap buffers.");
            Release();
            return false;
        }
        return true;
    }

    void OceanClipmap::Draw(RenderContext& context, IMaterial* material, const Ocean& ocean)
    {
        const int32 cells = static_cast<int32>(ocean.GridResolution);
        const int32 levels = ocean.MaxLODLevels;
        if (cells < 32 || cells > 256 || (cells & (cells - 1)) != 0 ||
            levels < 1 || levels > 16 || !std::isfinite(ocean.MinGridWorldSize) || ocean.MinGridWorldSize < 0.01f)
            return;

        int32 slot = 0;
        while ((32 << slot) < cells)
            ++slot;
        Grid& grid = m_Grids[slot];
        // A 256-cell side has 257 vertices, exceeding the 16-bit index range.
        if (!grid.Indices && !(cells == 256 ? grid.Init<uint32>(cells) : grid.Init<uint16>(cells)))
            return;

        const auto& view = context.view;
        const float y = ocean.GetPosition().Y - view.Origin.Y;
        const float height = Math::Abs(view.Position.Y - y);
        const float sides = view.ViewInfo.X * view.ViewInfo.X + view.ViewInfo.Y * view.ViewInfo.Y;
        const float range = view.IsOrthographicProjection() ? Math::Sqrt(view.Far * view.Far + sides) : view.Far * Math::Sqrt(1.0f + sides);
        const float limit = Math::Max(range, WaterPass::MapSpan * 0.5f) + WaterPass::MaxWaveAmplitude;

        const int32 centerIndices = cells * cells * 6;
        const int32 ringIndices = centerIndices * 3 / 4;
        const float minCell = ocean.MinGridWorldSize / cells;
        const float morphEnd = Math::Min(cells * 0.46875f, cells * 0.5f - 2.0f);

        // Preserve the low cell bits for all levels, including negative world coordinates.
        // The shader joins rings in this common integer grid before applying the meter scale.
        const double cellX = Math::Floor((static_cast<double>(view.Origin.X) + view.Position.X) / minCell);
        const double cellZ = Math::Floor((static_cast<double>(view.Origin.Z) + view.Position.Z) / minCell);
        const int32 period = 1 << levels;
        const int32 phaseX = static_cast<int32>(cellX - Math::Floor(cellX / period) * period);
        const int32 phaseZ = static_cast<int32>(cellZ - Math::Floor(cellZ / period) * period);
        const double baseX = cellX * minCell - view.Origin.X;
        const double baseZ = cellZ * minCell - view.Origin.Z;
        auto& water = context.list->WaterDraws[material];
        water.OceanCellSize = minCell;
        water.OceanGrid = Float4(static_cast<float>(baseX - Math::Floor(view.Position.X / 1024.0) * 1024.0),
                                 static_cast<float>(baseZ - Math::Floor(view.Position.Z / 1024.0) * 1024.0),
                                 static_cast<float>(phaseX), static_cast<float>(phaseZ));

        bool center = true;
        for (int32 level = 0; level < levels; ++level)
        {
            const int32 stride = 1 << level;
            const float step = minCell * stride;
            if (level + 1 < levels && height >= morphEnd * step)
                continue;

            // Each center snaps to two cells. The next lower bit selects the finer cutout.
            const int32 mask = 2 * stride - 1;
            const int32 variant = ((phaseX >> level) & 1) + 2 * ((phaseZ >> level) & 1);
            const Float3 origin(static_cast<float>(baseX - (phaseX & mask) * static_cast<double>(minCell)), y,
                                static_cast<float>(baseZ - (phaseZ & mask) * static_cast<double>(minCell)));
            const float radius = step * (cells / 2);

            DrawCall draw;
            draw.Geometry.vertexLayout     = &StaticMeshVertexFactory::GetLayout();
            draw.Geometry.VertexBuffers[0] = grid.Positions;
            draw.Geometry.VertexBuffers[1] = grid.Attributes;
            draw.Geometry.IndexBuffer      = grid.Indices;
            draw.Draw.StartIndex           = center ? 0 : centerIndices + variant * ringIndices;
            draw.Draw.IndicesCount         = center ? centerIndices : ringIndices;
            draw.InstanceCount             = 1;
            draw.Material                  = material;
            draw.World                     = Matrix::Scaling(step, 1.0f, step);
            draw.World.SetTranslation(origin);
            draw.WorldDeterminantSign      = 1.0f;
            draw.ObjectPosition            = origin;
            draw.ObjectRadius              = (radius + WaterPass::MaxWaveAmplitude) * 1.5f;
            draw.Surface.PrevWorld         = draw.World;
            draw.Surface.GeometrySize      = Float3(cells, 0, cells);
            draw.Surface.LightmapUVsArea   = Rectangle::Empty;
            context.list->AddDrawCall(context, DrawPass::WaterSurface, ocean.GetStaticFlags(), draw, false);
            center = false;
            if (radius - step * 2.0f >= limit)
                break;
        }
    }
} // namespace SE
