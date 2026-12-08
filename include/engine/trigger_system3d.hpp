#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>

#include "engine/collision_system3d.hpp"
#include "engine/trigger_component3d.hpp"

namespace spk
{
	class TriggerSystem3D final : public CollisionSystem3D
	{
	public:
		struct Statistics
		{
			std::size_t zones = 0;
			std::size_t overlapCandidates = 0;
			std::size_t sweepCandidates = 0;
			std::size_t unresolvedSweeps = 0;
		};

	private:
		friend class EngineHeadless;
		struct Frame;
		using Presence = std::map<std::uint64_t, TriggerHit>;
		std::unique_ptr<Frame> _before;
		std::map<std::uint64_t, Presence> _inside;
		Statistics _statistics;

		[[nodiscard]] std::unique_ptr<Frame> _capture();

	protected:
		void _beginFrame() override;
		[[nodiscard]] bool _updatesAfterSystems() const noexcept override
		{
			return true;
		}
		void _updateState(UpdateContext &context) override;

	public:
		TriggerSystem3D();
		~TriggerSystem3D() override;
		void attach(EngineHeadless *engine) override;
		[[nodiscard]] const Statistics &statistics() const noexcept
		{
			return _statistics;
		}
	};
}
