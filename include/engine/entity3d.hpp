#pragma once

#include <atomic>
#include <cstdint>
#include <memory>

#include "engine/entity.hpp"

namespace spk
{
	class Transform3D;

	class Entity3D : public Entity,
					 public Registry<Entity3D, EngineHeadless *>::Object
	{
	private:
		friend class TriggerSystem3D;
		inline static std::atomic_uint64_t _nextTriggerIdentity{1};
		const std::uint64_t _triggerIdentity = _nextTriggerIdentity.fetch_add(1, std::memory_order_relaxed);
		std::shared_ptr<int> _triggerLifetime;
		Transform3D &_transform;
		InherenceTrait<Entity>::OnParentEditionContract _onParentEditionContract;

	public:
		Entity3D(const std::string &name, Entity *parent = nullptr);

		[[nodiscard]] Transform3D &transform();
		[[nodiscard]] const Transform3D &transform() const;
	};
}
