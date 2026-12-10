#pragma once

#include <string>

#include "engine/registry.hpp"
#include "graphics/voxel/graphics.hpp"
#include "rendering/engine/rendering_component.hpp"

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
