#pragma once

#include <cstddef>

#include "engine/system.hpp"
#include "motion/character_controller.hpp"

namespace spk
{
	class CharacterMovementSystem final : public System
	{
	private:
		double _fixedDelta = 1.0 / 60.0;
		double _accumulator = 0.0;
		std::size_t _maxCatchupTicks = 8;

	protected:
		void _updateState(UpdateContext &context) override;

	public:
		explicit CharacterMovementSystem(const std::string &name = "Character movement") :
			System(name)
		{
		}

		void attach(EngineHeadless *engine) override;
		void setFixedDelta(double seconds);
		[[nodiscard]] double fixedDelta() const noexcept;

		// Explicit owner-thread fixed step for deterministic headless replay.
		// Exactly one active solid CapsuleCollider and one controller are
		// required per controlled entity. Parent transforms must be identity.
		void tick();
	};
}
