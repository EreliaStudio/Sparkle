#pragma once

#include "engine/ecs/component.hpp"
#include "engine/ecs2d/entity2d.hpp"

#include <string>

namespace spk
{
	class Component2D : public Component,
						public Registry<Component2D, Simulation *>::Object
	{
	public:
		Component2D(
			const std::string &name = "Unnamed component",
			Entity2D *owner = nullptr);
		explicit Component2D(Entity2D *owner);

		void attach(Entity *owner) override;

		[[nodiscard]] Entity2D *owner() override;
		[[nodiscard]] const Entity2D *owner() const override;
	};
}
