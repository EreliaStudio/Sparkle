#pragma once

#include <string>

#include "core/patterns/trait/activable_trait.hpp"
#include "core/patterns/trait/name_trait.hpp"
#include "core/patterns/trait/updatable_trait.hpp"
#include "engine/ecs/contextualizable_trait.hpp"

namespace spk
{
	struct UpdateContext;
	class Simulation;

	class System : public ContextualizableTrait<Simulation *>,
				   public ActivableTrait,
				   public NameTrait,
				   public UpdatableTrait
	{
	protected:
		[[nodiscard]] bool _canUpdate() const override;

	public:
		System(
			const std::string &name = "Unnamed system",
			Simulation *engine = nullptr);
		explicit System(Simulation *engine);

		virtual ~System() = default;

		virtual void attach(Simulation *engine);

		[[nodiscard]] Simulation *engine();
		[[nodiscard]] const Simulation *engine() const;
	};
}
