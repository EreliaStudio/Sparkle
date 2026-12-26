#pragma once

#include <string>

#include "engine/rendering/3d/rendering_component.hpp"
#include "engine/rendering/voxel/graphics.hpp"
#include "engine/ecs/registry.hpp"

namespace spk::Voxel
{
	class Renderer final : public spk::RenderingComponent3D,
						   public spk::Registry<Renderer, spk::Simulation *>::Object,
						   public Graphics
	{
	public:
		using Graphics::geometry;

		explicit Renderer(const std::string &name = "Voxel renderer", spk::Entity3D *owner = nullptr);
	};
}
