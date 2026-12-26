#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "core/patterns/trait/updatable_trait.hpp"
#include "core/runtime/update_context.hpp"

namespace
{
	class UpdatableProbe : public spk::UpdatableTrait
	{
	public:
		bool canUpdate = true;
		std::vector<std::string> calls;

	protected:
		[[nodiscard]] bool _canUpdate() const override
		{
			return canUpdate;
		}

		void _beforeUpdate(spk::UpdateContext &) override
		{
			calls.emplace_back("before");
		}

		void _updateState(spk::UpdateContext &) override
		{
			calls.emplace_back("update");
		}

		void _afterUpdate(spk::UpdateContext &) override
		{
			calls.emplace_back("after");
		}
	};
}

TEST(UpdatableTraitTest, RunsPhasesInOrderAndHonorsEligibility)
{
	spk::UpdateContext context{.time = {}, .deltaTime = {}};
	UpdatableProbe probe;

	probe.updateState(context);
	EXPECT_EQ(probe.calls, (std::vector<std::string>{"before", "update", "after"}));

	probe.calls.clear();
	probe.canUpdate = false;
	probe.updateState(context);
	EXPECT_TRUE(probe.calls.empty());
}
