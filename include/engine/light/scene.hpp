#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "engine/light/selection.hpp"

namespace spk
{
	class Camera3D;
	class Entity;
	class Simulation;
	class Transform3D;
}

namespace spk::Light
{
	class Channel;
	class Contributor;

	// Per-simulation direct-light scene state. It owns the light, transform and
	// entity subscriptions, the per-context registration ordinal sequence and
	// the candidate capture used by Light::Channel. Channels register with the
	// scene for invalidation; the scene does not own them or any GPU resources.
	class Scene final
	{
	private:
		friend class Channel;

		struct Impl;
		mutable std::mutex _mutex;
		std::unique_ptr<Impl> _impl;

		[[nodiscard]] std::vector<Selection::Entry> _captureCandidates(const Camera3D &camera) const;
		void _invalidateAllChannelsLocked();
		void _onEntityChangedLocked(const Entity &entity);
		void _onTransformChangedLocked(const Transform3D &transform);

	public:
		explicit Scene(Simulation &simulation);
		~Scene();

		Scene(const Scene &) = delete;
		Scene &operator=(const Scene &) = delete;
		Scene(Scene &&) = delete;
		Scene &operator=(Scene &&) = delete;

		// Registers a channel for scene invalidation. The camera owner, when
		// supplied, scopes transform/entity invalidation to views using it.
		void attachChannel(Channel &channel, const Entity *cameraOwner);
		void updateChannelCamera(Channel &channel, const Entity *cameraOwner);
		void detachChannel(Channel &channel) noexcept;

		[[nodiscard]] std::vector<Selection::Entry> captureCandidates(const Camera3D &camera) const;
	};
}
