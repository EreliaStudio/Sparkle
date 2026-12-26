#include "engine/light/scene.hpp"

#include <algorithm>
#include <unordered_map>
#include <utility>

#include "engine/ecs/entity.hpp"
#include "engine/ecs/registry.hpp"
#include "engine/ecs/simulation.hpp"
#include "engine/ecs3d/transform3d.hpp"
#include "engine/light/channel.hpp"
#include "engine/light/contributor.hpp"
#include "engine/light/directional.hpp"
#include "engine/light/frustum.hpp"
#include "engine/light/point.hpp"
#include "engine/light/spot.hpp"

namespace spk::Light
{
	struct Scene::Impl
	{
		struct LightContracts
		{
			Contributor::OnEditionContract edition;
			Contributor::ActivationContract activation;
			Contributor::DeactivationContract deactivation;
		};
		struct EntityContracts
		{
			Entity::ActivationContract activation;
			Entity::DeactivationContract deactivation;
			Entity::OnParentEditionContract parent;
		};
		struct ChannelRegistration
		{
			Channel *channel;
			const Entity *cameraOwner;
		};

		Simulation *simulation;
		Registry<Contributor, Simulation *>::OnEditionContract lightAddition;
		Registry<Contributor, Simulation *>::OnEditionContract lightRemoval;
		Registry<Transform3D, Simulation *>::OnEditionContract transformAddition;
		Registry<Transform3D, Simulation *>::OnEditionContract transformRemoval;
		Registry<Entity, Simulation *>::OnEditionContract entityAddition;
		Registry<Entity, Simulation *>::OnEditionContract entityRemoval;
		std::unordered_map<Contributor *, LightContracts> lights;
		std::unordered_map<Transform3D *, Transform3D::OnEditionContract> transforms;
		std::unordered_map<Entity *, EntityContracts> entities;
		std::vector<ChannelRegistration> channels;
		std::uint64_t nextRegistrationOrder = 0;

		explicit Impl(Simulation &value) :
			simulation(&value)
		{
		}
	};

	namespace
	{
		bool isDescendantOf(const Entity *candidate, const Entity *ancestor) noexcept
		{
			for (const Entity *current = candidate; current != nullptr; current = current->parent())
			{
				if (current == ancestor)
				{
					return true;
				}
			}
			return false;
		}
	}

	Scene::Scene(Simulation &simulation) :
		_impl(std::make_unique<Impl>(simulation))
	{
		auto &lights = Registry<Contributor, Simulation *>::instance();
		_impl->lightAddition = lights.subscribeToAddition(&simulation, [this](Simulation *const &, Contributor *light) {
			const std::lock_guard lock(_mutex);
			auto &state = *_impl;
			if (!state.lights.contains(light))
			{
				Impl::LightContracts contracts;
				contracts.edition = light->subscribeToEdition([this](const Contributor &) {
					const std::lock_guard callbackLock(_mutex);
					_invalidateAllChannelsLocked();
				});
				contracts.activation = light->subscribeToActivation([this] {
					const std::lock_guard callbackLock(_mutex);
					_invalidateAllChannelsLocked();
				});
				contracts.deactivation = light->subscribeToDeactivation([this] {
					const std::lock_guard callbackLock(_mutex);
					_invalidateAllChannelsLocked();
				});
				state.lights.emplace(light, std::move(contracts));
				const std::uint64_t nextOrder = Contributor::nextRegistrationOrder(state.nextRegistrationOrder);
				light->_setRegistrationOrder(nextOrder);
				state.nextRegistrationOrder = nextOrder;
			}
			_invalidateAllChannelsLocked();
		});
		_impl->lightRemoval = lights.subscribeToRemoval(&simulation, [this](Simulation *const &, Contributor *light) {
			const std::lock_guard lock(_mutex);
			_impl->lights.erase(light);
			_invalidateAllChannelsLocked();
		});
		for (Contributor *light : lights.elements(&simulation))
		{
			const std::lock_guard lock(_mutex);
			if (!_impl->lights.contains(light))
			{
				Impl::LightContracts contracts;
				contracts.edition = light->subscribeToEdition([this](const Contributor &) {
					const std::lock_guard callbackLock(_mutex);
					_invalidateAllChannelsLocked();
				});
				contracts.activation = light->subscribeToActivation([this] {
					const std::lock_guard callbackLock(_mutex);
					_invalidateAllChannelsLocked();
				});
				contracts.deactivation = light->subscribeToDeactivation([this] {
					const std::lock_guard callbackLock(_mutex);
					_invalidateAllChannelsLocked();
				});
				_impl->lights.emplace(light, std::move(contracts));
			}
		}

		auto &transforms = Registry<Transform3D, Simulation *>::instance();
		_impl->transformAddition = transforms.subscribeToAddition(&simulation, [this](Simulation *const &, Transform3D *transform) {
			const std::lock_guard lock(_mutex);
			if (!_impl->transforms.contains(transform))
			{
				_impl->transforms.emplace(transform, transform->subscribeToEdition([this](const Transform3D &changed) {
					const std::lock_guard callbackLock(_mutex);
					_onTransformChangedLocked(changed);
				}));
			}
			if (transform->owner() != nullptr)
			{
				_onEntityChangedLocked(*transform->owner());
			}
		});
		_impl->transformRemoval = transforms.subscribeToRemoval(&simulation, [this](Simulation *const &, Transform3D *transform) {
			const std::lock_guard lock(_mutex);
			_impl->transforms.erase(transform);
			_invalidateAllChannelsLocked();
		});
		for (Transform3D *transform : transforms.elements(&simulation))
		{
			const std::lock_guard lock(_mutex);
			if (!_impl->transforms.contains(transform))
			{
				_impl->transforms.emplace(transform, transform->subscribeToEdition([this](const Transform3D &changed) {
					const std::lock_guard callbackLock(_mutex);
					_onTransformChangedLocked(changed);
				}));
			}
		}

		auto &entities = Registry<Entity, Simulation *>::instance();
		_impl->entityAddition = entities.subscribeToAddition(&simulation, [this](Simulation *const &, Entity *entity) {
			const std::lock_guard lock(_mutex);
			if (!_impl->entities.contains(entity))
			{
				Impl::EntityContracts contracts;
				contracts.activation = entity->subscribeToActivation([this, entity] {
					const std::lock_guard callbackLock(_mutex);
					_onEntityChangedLocked(*entity);
				});
				contracts.deactivation = entity->subscribeToDeactivation([this, entity] {
					const std::lock_guard callbackLock(_mutex);
					_onEntityChangedLocked(*entity);
				});
				contracts.parent = entity->subscribeToParentEdition([this, entity](const Entity *) {
					const std::lock_guard callbackLock(_mutex);
					_onEntityChangedLocked(*entity);
				});
				_impl->entities.emplace(entity, std::move(contracts));
			}
		});
		_impl->entityRemoval = entities.subscribeToRemoval(&simulation, [this](Simulation *const &, Entity *entity) {
			const std::lock_guard lock(_mutex);
			_impl->entities.erase(entity);
		});
		for (Entity *entity : entities.elements(&simulation))
		{
			const std::lock_guard lock(_mutex);
			if (!_impl->entities.contains(entity))
			{
				Impl::EntityContracts contracts;
				contracts.activation = entity->subscribeToActivation([this, entity] {
					const std::lock_guard callbackLock(_mutex);
					_onEntityChangedLocked(*entity);
				});
				contracts.deactivation = entity->subscribeToDeactivation([this, entity] {
					const std::lock_guard callbackLock(_mutex);
					_onEntityChangedLocked(*entity);
				});
				contracts.parent = entity->subscribeToParentEdition([this, entity](const Entity *) {
					const std::lock_guard callbackLock(_mutex);
					_onEntityChangedLocked(*entity);
				});
				_impl->entities.emplace(entity, std::move(contracts));
			}
		}
	}

	Scene::~Scene()
	{
		const std::lock_guard lock(_mutex);
		for (const auto &registration : _impl->channels)
		{
			if (registration.channel != nullptr)
			{
				const std::lock_guard channelLock(registration.channel->_mutex);
				if (registration.channel->_scene == this)
				{
					registration.channel->_scene = nullptr;
				}
			}
		}
	}

	void Scene::_invalidateAllChannelsLocked()
	{
		for (const auto &registration : _impl->channels)
		{
			if (registration.channel != nullptr)
			{
				registration.channel->invalidate();
			}
		}
	}

	void Scene::_onEntityChangedLocked(const Entity &entity)
	{
		const auto &lights = Registry<Contributor, Simulation *>::instance().elements(_impl->simulation);
		const bool affectsLights = std::ranges::any_of(lights, [&entity](const Contributor *light) {
			return light != nullptr && light->owner() != nullptr && isDescendantOf(light->owner(), &entity);
		});
		if (affectsLights)
		{
			_invalidateAllChannelsLocked();
			return;
		}
		for (const auto &registration : _impl->channels)
		{
			if (registration.channel != nullptr && registration.cameraOwner != nullptr &&
				isDescendantOf(registration.cameraOwner, &entity))
			{
				registration.channel->invalidate();
			}
		}
	}

	void Scene::_onTransformChangedLocked(const Transform3D &transform)
	{
		if (transform.owner() != nullptr)
		{
			_onEntityChangedLocked(*transform.owner());
		}
	}

	void Scene::attachChannel(Channel &channel, const Entity *cameraOwner)
	{
		const std::lock_guard lock(_mutex);
		const auto it = std::ranges::find_if(_impl->channels, [&channel](const Impl::ChannelRegistration &entry) {
			return entry.channel == &channel;
		});
		if (it == _impl->channels.end())
		{
			_impl->channels.push_back({&channel, cameraOwner});
		}
		else
		{
			it->cameraOwner = cameraOwner;
		}
	}

	void Scene::updateChannelCamera(Channel &channel, const Entity *cameraOwner)
	{
		const std::lock_guard lock(_mutex);
		const auto it = std::ranges::find_if(_impl->channels, [&channel](const Impl::ChannelRegistration &entry) {
			return entry.channel == &channel;
		});
		if (it != _impl->channels.end())
		{
			it->cameraOwner = cameraOwner;
		}
		channel.invalidate();
	}

	void Scene::detachChannel(Channel &channel) noexcept
	{
		const std::lock_guard lock(_mutex);
		std::erase_if(_impl->channels, [&channel](const Impl::ChannelRegistration &entry) {
			return entry.channel == &channel;
		});
	}

	std::vector<Selection::Entry> Scene::_captureCandidates(const Camera3D &camera) const
	{
		const Frustum frustum = Frustum::fromViewProjection(camera.viewProjectionMatrix());
		std::vector<Selection::Entry> candidates;
		const auto &lights = Registry<Contributor, Simulation *>::instance().elements(_impl->simulation);
		candidates.reserve(lights.size());
		for (const Contributor *light : lights)
		{
			if (light == nullptr || light->registrationOrder() == 0 || !light->isEffectivelyActive() || light->owner() == nullptr)
			{
				continue;
			}
			Selection::Entry entry;
			entry.registrationOrder = light->registrationOrder();
			entry.color = light->color();
			entry.intensity = light->intensity();
			entry.priorityWeight = light->priorityWeight();
			entry.castsShadows = light->castsShadows();
			entry.shadowResolution = light->shadowResolution();
			entry.shadowFilter = light->shadowFilter();
			if (const auto *point = dynamic_cast<const Point *>(light))
			{
				entry.type = Selection::Type::Point;
				entry.position = point->worldPosition();
				entry.range = point->range();
				entry.score = point->priorityScore(frustum, camera.position());
			}
			else if (const auto *spot = dynamic_cast<const Spot *>(light))
			{
				entry.type = Selection::Type::Spot;
				entry.position = spot->worldPosition();
				entry.direction = spot->worldDirection();
				entry.range = spot->range();
				entry.angle = spot->angle();
				entry.score = spot->priorityScore(frustum, camera.position());
			}
			else if (const auto *directional = dynamic_cast<const Directional *>(light))
			{
				entry.type = Selection::Type::Directional;
				entry.direction = directional->worldDirection();
				entry.shadowDistance = directional->shadowDistance();
			}
			else
			{
				continue;
			}
			candidates.push_back(entry);
		}
		return candidates;
	}

	std::vector<Selection::Entry> Scene::captureCandidates(const Camera3D &camera) const
	{
		const std::lock_guard lock(_mutex);
		return _captureCandidates(camera);
	}
}
