#pragma once

#include <string>

#include "engine/registry.hpp"
#include "engine/rendering/rendering_component.hpp"
#include "engine/voxel/graphics/graphics.hpp"

namespace spk::Voxel
{
	class Renderer final : public spk::RenderingComponent3D,
						   public spk::Registry<Renderer, spk::EngineHeadless *>::Object,
						   public Graphics
	{
	public:
		using Graphics::geometry;

		explicit Renderer(const std::string &name = "Voxel renderer", spk::Entity3D *owner = nullptr);
	};
}
