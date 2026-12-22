#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <typeinfo>
#include <utility>
#include <vector>

#include "core/geometry/ray.hpp"
#include "core/math/rect2d.hpp"
#include "engine/ecs/constants.hpp"
#include "engine/ecs/entity.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/system_collection.hpp"

namespace spk
{
	struct UpdateContext;
	struct SimulationRuntime;

	class Simulation : public SystemCollection
	{
	private:
		using SystemCollection::registerSystem;
		using SystemCollection::unregisterSystem;

		friend struct SimulationRuntime;
		friend Services services(const Simulation *engine);

		Services _services;
		Entity _root;
		spk::Rect2D _geometry{};
		std::unique_ptr<SimulationRuntime> _runtime;

	public:
		using Constants = SimulationConstants;

		Simulation();
		virtual ~Simulation();

		void addEntity(Entity *entity);
		void removeEntity(Entity *entity);

		template <typename TSystemType, typename... TArgs>
			requires std::derived_from<TSystemType, System>
		TSystemType &addSystem(TArgs &&...args)
		{
			for (const auto &existing : systems())
			{
				const System &existingSystem = *existing;
				if (typeid(existingSystem) == typeid(TSystemType))
				{
					throw std::logic_error("An engine can only own one system of each concrete type");
				}
			}

			std::unique_ptr<TSystemType> system =
				std::make_unique<TSystemType>(std::forward<TArgs>(args)...);

			TSystemType &result = *system;
			result.attach(this);
			registerSystem(std::move(system));

			return result;
		}

		void removeSystem(System &system);

		[[nodiscard]] Entity &root() noexcept;
		[[nodiscard]] const Entity &root() const noexcept;

		void handleGeometryChange(const spk::Rect2D &geometry);
		[[nodiscard]] const spk::Rect2D &geometry() const noexcept;
		void updateState(UpdateContext &context);
	};
}
