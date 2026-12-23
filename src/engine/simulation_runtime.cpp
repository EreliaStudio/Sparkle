#include "engine/ecs/simulation.hpp"

#include "core/base/exception.hpp"
#include "core/runtime/update_context.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/light/contributor.hpp"
#include "engine/ecs/services.hpp"

#include <mutex>

namespace spk
{
	struct SimulationRuntime
	{
		ColliderQueryService colliders;
		IntersectionService intersection;
		RaycastService raycast;
		ShapeCastService shapeCast;
		mutable std::mutex lightRegistrationMutex;
		std::uint64_t lastLightRegistrationOrder = 0;
		Registry<Light::Contributor, Simulation *>::OnEditionContract lightAddition;

		SimulationRuntime(Simulation &engine, Services::Data &services) :
			colliders(*services.bvh),
			intersection(colliders),
			raycast(*services.bvh),
			shapeCast(engine)
		{
			lightAddition = Registry<Light::Contributor, Simulation *>::instance().subscribeToAddition(
				&engine,
				[this](Simulation *const &, Light::Contributor *light) {
					const std::scoped_lock lock(lightRegistrationMutex);
					const std::uint64_t nextOrder = Light::Contributor::nextRegistrationOrder(lastLightRegistrationOrder);
					light->_setRegistrationOrder(nextOrder);
					lastLightRegistrationOrder = nextOrder;
				});
		}
	};

	Simulation::Simulation() :
		_services(std::make_shared<Services::Data>()),
		_root("Simulation root")
	{
		_runtime = std::make_unique<SimulationRuntime>(*this, *_services._data);
		_services._data->colliders = &_runtime->colliders;
		_services._data->intersection = &_runtime->intersection;
		_services._data->raycast = &_runtime->raycast;
		_services._data->shapeCast = &_runtime->shapeCast;
		_root.changeContext(this);
	}

	Simulation::~Simulation()
	{
		_services._data->colliders = nullptr;
		_services._data->intersection = nullptr;
		_services._data->raycast = nullptr;
		_services._data->shapeCast = nullptr;
		while (!_root.children().empty())
		{
			try
			{
				_root.children().back()->clearParent();
			} catch (...)
			{
				logException(std::current_exception(), "Entity detachment observer failed during engine destruction");
			}
		}

		Registry<Entity, Simulation *> &entityRegistry = Registry<Entity, Simulation *>::instance();
		while (!entityRegistry.elements(this).empty())
		{
			try
			{
				(*entityRegistry.elements(this).begin())->changeContext(nullptr);
			} catch (...)
			{
				logException(std::current_exception(), "Context observer failed during engine destruction");
			}
		}

		while (!systems().empty())
		{
			removeSystem(*systems().back());
		}
		_runtime.reset();
	}
}
