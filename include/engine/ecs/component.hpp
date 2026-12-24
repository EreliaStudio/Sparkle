#pragma once

#include <string>

#include "core/patterns/trait/geometry_state_trait.hpp"
#include "core/math/rect2d.hpp"
#include "engine/ecs/entity_attachment.hpp"
#include "engine/ecs/registry.hpp"

namespace spk
{
	class Entity;
	class Simulation;

	class Component : public EntityAttachment,
					  public Registry<Component, Simulation *>::Object,
					  public GeometryStateTrait
	{
	public:
		Component(
			const std::string &name = "Unnamed component",
			Entity *owner = nullptr);
		explicit Component(Entity *owner);

		~Component() override = default;
	};
}
