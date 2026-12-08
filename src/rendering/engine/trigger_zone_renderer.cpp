#include "rendering/engine/trigger_zone_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

#include "engine/trigger_component3d.hpp"

namespace spk
{
	TriggerZoneRenderer::TriggerZoneRenderer(const std::string &name) :
		LineRenderer3D(name)
	{
	}

	void TriggerZoneRenderer::setColor(RGB color)
	{
		if (!std::isfinite(color.r) || !std::isfinite(color.g) || !std::isfinite(color.b) || color.r < 0 || color.g < 0 || color.b < 0)
		{
			throw std::invalid_argument("TriggerZoneRenderer requires finite nonnegative color channels");
		}
		_color = color;
	}

	const RGB &TriggerZoneRenderer::color() const noexcept
	{
		return _color;
	}

	void TriggerZoneRenderer::buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context)
	{
		if (owner() == nullptr || !canContribute() || !context.isLayerMaskCompatible(effectiveLayerMask()))
		{
			return;
		}
		std::vector<LineRenderer3D::Geometry> lines;
		for (const auto *collider : owner()->getComponents<Collider>())
		{
			if (!collider->hasGeometry() || !collider->isEffectivelyActive() || (collider->groupMask() & TriggerComponent3D::TriggerMask).none())
			{
				continue;
			}
			std::vector<Collider::ContactShape> parts;
			collider->_collectContactShapes(parts);
			for (const auto &part : parts)
			{
				if (!part.shape || part.shape->empty())
				{
					continue;
				}
				Mesh3D::Builder mesh;
				for (const auto &vertex : part.shape->vertices())
				{
					const auto world = part.transform * Vector4{vertex.x, vertex.y, vertex.z, 1};
					(void)mesh.addVertex({{world.x, world.y, world.z}, {}});
				}
				const auto indices = part.shape->indices();
				std::set<std::pair<spk::Geometry::Mesh::Index, spk::Geometry::Mesh::Index>> edges;
				for (std::size_t i = 0; i < indices.size(); i += 3)
				{
					for (std::size_t j = 0; j < 3; ++j)
					{
						const auto a = indices[i + j], b = indices[i + (j + 1) % 3];
						if (a != b && edges.emplace((std::min)(a, b), (std::max)(a, b)).second)
						{
							mesh.addIndex(a);
							mesh.addIndex(b);
						}
					}
				}
				lines.push_back({std::move(mesh).build(), _color});
			}
		}
		bind(std::move(lines), true);
		LineRenderer3D::buildViewRenderSnapshot(builder, context);
	}
}
