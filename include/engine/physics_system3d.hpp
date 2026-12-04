#pragma once

#include "engine/system.hpp"

#include <cstddef>

namespace spk
{
	class PhysicsSystem3D final : public System
	{
	public:
		struct Statistics
		{
			std::size_t activeBodies = 0;
			std::size_t casts = 0;
			std::size_t iterations = 0;
		};

	private:
		Statistics _statistics;
		struct MotionState;

	protected:
		void _updateState(UpdateContext &context) override;

	public:
		PhysicsSystem3D();
		[[nodiscard]] const Statistics &statistics() const noexcept;
	};
}
