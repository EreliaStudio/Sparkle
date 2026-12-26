#include "engine/ecs/simulation.hpp"

#include "core/base/exception.hpp"
#include "core/runtime/update_context.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs/services.hpp"
#include "engine/light/scene.hpp"

namespace spk
{
	struct SimulationRuntime
	{
		ColliderBroadPhaseService colliders;
		IntersectionService intersection;
		RaycastService raycast;
		ShapeCastService shapeCast;
		Light::Scene lightScene;

		SimulationRuntime(Simulation &engine, Services::Data &services) :
			colliders(*services.bvh),
			intersection(colliders),
			raycast(*services.bvh),
			shapeCast(colliders, engine),
			lightScene(engine)
		{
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
		_services._data->lightScene = &_runtime->lightScene;
		_root.changeContext(this);
	}

	Simulation::~Simulation()
	{
		_services._data->colliders = nullptr;
		_services._data->intersection = nullptr;
		_services._data->raycast = nullptr;
		_services._data->shapeCast = nullptr;
		_services._data->lightScene = nullptr;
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
