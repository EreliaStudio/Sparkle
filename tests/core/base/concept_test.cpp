#include <cstddef>
#include <functional>
#include <vector>

#include <gtest/gtest.h>

#include "core/base/concept.hpp"

struct TestRecord
{
	int value;

	[[nodiscard]] bool operator==(const TestRecord &) const = default;
};

namespace std
{
	template <>
	struct hash<TestRecord>
	{
		[[nodiscard]] std::size_t operator()(const TestRecord &record) const noexcept
		{
			return static_cast<std::size_t>(record.value);
		}
	};
}

static_assert(spk::Hashable<TestRecord>);
static_assert(!spk::Hashable<std::vector<int>>);

TEST(BaseConceptTest, HashableUsesEqualityAndStdHash)
{
	EXPECT_EQ(std::hash<TestRecord>{}(TestRecord{42}), 42u);
}
