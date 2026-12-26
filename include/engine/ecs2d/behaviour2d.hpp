#pragma once

#include "engine/ecs/behaviour.hpp"
#include "engine/ecs2d/entity2d.hpp"

#include <string>

namespace spk
{
	class Behaviour2D : public Behaviour,
						public spk::Registry<Behaviour2D, Simulation *>::Object
	{
	public:
		Behaviour2D(
			const std::string &name = "Unnamed behaviour",
			Entity2D *owner = nullptr);
		explicit Behaviour2D(Entity2D *owner);

		void attach(Entity *owner) override;

		[[nodiscard]] Entity2D *owner() override;
		[[nodiscard]] const Entity2D *owner() const override;
	};
}
