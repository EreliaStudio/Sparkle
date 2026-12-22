#include <gtest/gtest.h>

#include "core/container/pool.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
	struct NonMovableElement
	{
		int value;

		explicit NonMovableElement(int value) :
			value(value)
		{
		}

		NonMovableElement(const NonMovableElement &) = delete;
		NonMovableElement(NonMovableElement &&) = delete;

		NonMovableElement &operator=(const NonMovableElement &) = delete;
		NonMovableElement &operator=(NonMovableElement &&) = delete;
	};

	struct ThrowingCopyAssignableElement
	{
		int value = 0;
		bool throwOnCopy = false;

		ThrowingCopyAssignableElement() = default;
		ThrowingCopyAssignableElement(const ThrowingCopyAssignableElement &) = delete;
		ThrowingCopyAssignableElement(ThrowingCopyAssignableElement &&) = delete;

		ThrowingCopyAssignableElement &operator=(const ThrowingCopyAssignableElement &other)
		{
			value = other.value;

			if (other.throwOnCopy)
			{
				throw std::runtime_error("copy failed");
			}

			throwOnCopy = other.throwOnCopy;
			return *this;
		}

		ThrowingCopyAssignableElement &operator=(ThrowingCopyAssignableElement &&) = delete;
	};

	struct NestedPoolElement : public std::vector<int>
	{
		using Pool = spk::Pool<NestedPoolElement>;
		using Lease = Pool::Lease;
	};

	struct TrackedElement
	{
		int *destructionCount;

		explicit TrackedElement(int &destructionCount) :
			destructionCount(&destructionCount)
		{
		}

		TrackedElement(const TrackedElement &) = delete;
		TrackedElement(TrackedElement &&) = delete;

		TrackedElement &operator=(const TrackedElement &) = delete;
		TrackedElement &operator=(TrackedElement &&) = delete;

		~TrackedElement()
		{
			++(*destructionCount);
		}
	};
}

using IntPool = spk::Pool<int>;

static_assert(std::is_copy_constructible_v<IntPool>);
static_assert(std::is_move_constructible_v<IntPool>);
static_assert(std::is_copy_assignable_v<IntPool>);
static_assert(std::is_move_assignable_v<IntPool>);

static_assert(std::is_copy_constructible_v<IntPool::Lease>);
static_assert(std::is_move_constructible_v<IntPool::Lease>);
static_assert(std::is_copy_assignable_v<IntPool::Lease>);
static_assert(std::is_move_assignable_v<IntPool::Lease>);

using NonMovablePool = spk::Pool<NonMovableElement>;

static_assert(!std::is_copy_constructible_v<NonMovablePool::Lease>);
static_assert(!std::is_copy_assignable_v<NonMovablePool::Lease>);

TEST(PoolTest, NestedElementCanExposePoolAndLeaseWhileBeingDefined)
{
	NestedPoolElement::Pool pool([]() {
		return new NestedPoolElement();
	});

	auto lease = pool.obtain();
	ASSERT_TRUE(lease);
	lease->push_back(42);
	EXPECT_EQ(lease->front(), 42);
}

TEST(PoolTest, DefaultFactoryCreatesAndRecyclesElement)
{
	IntPool pool;
	int *firstAddress = nullptr;

	{
		auto first = pool.obtain();
		ASSERT_TRUE(first);
		EXPECT_EQ(*first, 0);

		firstAddress = first.get();
		*first = 42;
	}

	ASSERT_EQ(pool.available(), 1u);

	{
		auto second = pool.obtain();
		EXPECT_EQ(second.get(), firstAddress);
		EXPECT_EQ(*second, 42);
	}

	EXPECT_EQ(pool.available(), 1u);
}

TEST(PoolTest, MutableFactoryRetainsStateAcrossAllocations)
{
	IntPool pool([next = 0]() mutable {
		return new int(++next);
	});
	auto first = pool.obtain();
	auto second = pool.obtain();
	EXPECT_EQ(*first, 1);
	EXPECT_EQ(*second, 2);
}

TEST(PoolTest, CopiedPoolClonesCurrentMutableFactoryState)
{
	IntPool source([next = 0]() mutable {
		return new int(++next);
	});
	auto first = source.obtain();
	IntPool copy(source);
	auto second = source.obtain();
	auto copied = copy.obtain();
	auto third = source.obtain();
	EXPECT_EQ(*first, 1);
	EXPECT_EQ(*second, 2);
	EXPECT_EQ(*copied, 2);
	EXPECT_EQ(*third, 3);
}

TEST(PoolTest, FactoryCanObtainFromItsOwnPool)
{
	IntPool pool;
	pool.setFactory([&pool, next = 0]() mutable {
		const int value = ++next;
		if (value == 1)
		{
			auto nested = pool.obtain();
			EXPECT_EQ(*nested, 2);
		}
		return new int(value);
	});
	auto first = pool.obtain();
	EXPECT_EQ(*first, 1);
}

TEST(PoolTest, FactoryCanReplaceItselfDuringAllocation)
{
	IntPool pool;
	pool.setFactory([&pool, value = 1]() {
		pool.setFactory([] {
			return new int(2);
		});
		return new int(value);
	});
	auto first = pool.obtain();
	auto second = pool.obtain();
	EXPECT_EQ(*first, 1);
	EXPECT_EQ(*second, 2);
}

TEST(PoolTest, ConcurrentAllocationsSerializeMutableFactoryState)
{
	IntPool pool([next = 0]() mutable {
		return new int(++next);
	});
	constexpr std::size_t ThreadCount = 8;
	constexpr std::size_t AllocationCount = 32;
	std::vector<std::vector<IntPool::Lease>> leases(ThreadCount);
	std::vector<std::jthread> threads;
	for (std::size_t index = 0; index < ThreadCount; ++index)
	{
		threads.emplace_back([&, index] {
			for (std::size_t allocation = 0; allocation < AllocationCount; ++allocation)
			{
				leases[index].push_back(pool.obtain());
			}
		});
	}
	threads.clear();
	std::vector<int> values;
	for (const auto &batch : leases)
	{
		for (const auto &lease : batch)
		{
			values.push_back(*lease);
		}
	}
	std::sort(values.begin(), values.end());
	for (std::size_t index = 0; index < values.size(); ++index)
	{
		EXPECT_EQ(values[index], static_cast<int>(index + 1));
	}
}

TEST(PoolTest, PerCallOnObtainRunsForNewAndRecycledElements)
{
	int obtainCount = 0;
	IntPool pool;

	auto onObtain = [&](int &value) {
		++obtainCount;
		value = 7;
	};

	{
		auto first = pool.obtain(onObtain);
		EXPECT_EQ(*first, 7);
		*first = 99;
	}

	{
		auto second = pool.obtain(onObtain);
		EXPECT_EQ(*second, 7);
	}

	EXPECT_EQ(obtainCount, 2);
}

TEST(PoolTest, PerCallOnObtainForwardsArguments)
{
	IntPool pool;

	auto value = pool.obtain(
		[](int &element, int base, int multiplier) {
			element = base * multiplier;
		},
		6,
		7);

	EXPECT_EQ(*value, 42);
}

TEST(PoolTest, PerCallOnObtainCanClearVectorWithoutReleasingCapacity)
{
	using Buffer = std::vector<int>;

	spk::Pool<Buffer> pool;
	auto clear = [](Buffer &buffer) {
		buffer.clear();
	};

	Buffer *firstAddress = nullptr;
	std::size_t retainedCapacity = 0;

	{
		auto first = pool.obtain(clear);
		firstAddress = first.get();

		first->reserve(128);
		first->resize(64, 12);
		retainedCapacity = first->capacity();

		ASSERT_GE(retainedCapacity, 128u);
		ASSERT_EQ(first->size(), 64u);
	}

	{
		auto second = pool.obtain(clear);

		EXPECT_EQ(second.get(), firstAddress);
		EXPECT_TRUE(second->empty());
		EXPECT_EQ(second->capacity(), retainedCapacity);
	}
}

TEST(PoolTest, CustomFactorySupportsNonDefaultConstructibleNonMovableElements)
{
	spk::Pool<NonMovableElement> pool([]() {
		return new NonMovableElement(73);
	});

	NonMovableElement *firstAddress = nullptr;

	{
		auto first = pool.obtain();
		firstAddress = first.get();
		EXPECT_EQ(first->value, 73);
		first->value = 91;
	}

	{
		auto second = pool.obtain();
		EXPECT_EQ(second.get(), firstAddress);
		EXPECT_EQ(second->value, 91);
	}
}

TEST(PoolTest, ThrowingOnObtainDiscardsElementAndWrapsCause)
{
	int destructionCount = 0;

	spk::Pool<TrackedElement> pool([&]() {
		return new TrackedElement(destructionCount);
	});

	try
	{
		(void)pool.obtain([](TrackedElement &) {
			throw std::runtime_error("prepare failed");
		});
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &exception)
	{
		EXPECT_EQ(exception.message(), "Pool on-obtain callback failed");
		ASSERT_NE(exception.cause(), nullptr);

		try
		{
			std::rethrow_exception(exception.cause());
		} catch (const std::runtime_error &cause)
		{
			EXPECT_STREQ(cause.what(), "prepare failed");
		} catch (...)
		{
			FAIL() << "Expected std::runtime_error cause";
		}
	}

	EXPECT_EQ(pool.available(), 0u);
	EXPECT_EQ(destructionCount, 1);
}

TEST(PoolTest, UnknownOnObtainExceptionIsWrappedAsUnknownCause)
{
	IntPool pool;

	try
	{
		(void)pool.obtain([](int &) {
			throw 42;
		});
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &exception)
	{
		EXPECT_EQ(exception.message(), "Pool on-obtain callback failed");
		ASSERT_NE(exception.cause(), nullptr);
		EXPECT_NE(
			std::string(exception.what()).find("Unknown exception"),
			std::string::npos);
	}
}

TEST(PoolTest, NullFactoryResultIsRejected)
{
	spk::Pool<int> pool([]() -> int * {
		return nullptr;
	});

	EXPECT_THROW((void)pool.obtain(), spk::Exception);
	EXPECT_EQ(pool.available(), 0u);
}

TEST(PoolTest, LeaseCanOutliveOriginatingPool)
{
	int destructionCount = 0;
	spk::Pool<TrackedElement>::Lease lease;

	{
		spk::Pool<TrackedElement> pool([&]() {
			return new TrackedElement(destructionCount);
		});

		lease = pool.obtain();
		EXPECT_EQ(destructionCount, 0);
	}

	EXPECT_EQ(destructionCount, 0);

	lease = {};

	EXPECT_EQ(destructionCount, 1);
}

TEST(PoolTest, LeaseMoveAssignmentRecyclesPreviouslyHeldElement)
{
	IntPool pool;

	auto first = pool.obtain();
	auto second = pool.obtain();

	int *firstAddress = first.get();
	int *secondAddress = second.get();

	ASSERT_NE(firstAddress, secondAddress);
	EXPECT_EQ(pool.available(), 0u);

	second = std::move(first);

	EXPECT_FALSE(first);
	EXPECT_EQ(second.get(), firstAddress);
	EXPECT_EQ(pool.available(), 1u);

	auto recycled = pool.obtain();
	EXPECT_EQ(recycled.get(), secondAddress);
}

TEST(PoolTest, ClearDestroysAvailableElementsWithoutTouchingOutstandingLeases)
{
	int destructionCount = 0;

	spk::Pool<TrackedElement> pool([&]() {
		return new TrackedElement(destructionCount);
	});

	auto outstanding = pool.obtain();

	{
		auto returned = pool.obtain();
	}

	ASSERT_EQ(pool.available(), 1u);

	pool.clear();

	EXPECT_EQ(pool.available(), 0u);
	EXPECT_EQ(destructionCount, 1);
	ASSERT_TRUE(outstanding);

	outstanding = {};

	EXPECT_EQ(destructionCount, 1);
	ASSERT_EQ(pool.available(), 1u);

	pool.clear();

	EXPECT_EQ(destructionCount, 2);
}

TEST(PoolTest, SetFactoryAffectsOnlyFutureAllocations)
{
	int firstFactoryCount = 0;
	int secondFactoryCount = 0;

	spk::Pool<int> pool([&]() {
		++firstFactoryCount;
		return new int(11);
	});

	int *recycledAddress = nullptr;

	{
		auto first = pool.obtain();
		recycledAddress = first.get();
		EXPECT_EQ(*first, 11);
	}

	pool.setFactory([&]() {
		++secondFactoryCount;
		return new int(22);
	});

	{
		auto recycled = pool.obtain();
		EXPECT_EQ(recycled.get(), recycledAddress);
		EXPECT_EQ(*recycled, 11);
	}

	auto recycled = pool.obtain();
	auto fresh = pool.obtain();

	EXPECT_EQ(*fresh, 22);
	EXPECT_EQ(firstFactoryCount, 1);
	EXPECT_EQ(secondFactoryCount, 1);
}

TEST(PoolTest, SetFactoryRejectsEmptyFactory)
{
	IntPool pool;

	EXPECT_THROW(pool.setFactory({}), spk::Exception);
}

TEST(PoolTest, PoolCopyConstructionCopiesFactoryIntoIndependentEmptyState)
{
	IntPool source([]() {
		return new int(17);
	});

	int *sourceElementAddress = nullptr;

	{
		auto sourceElement = source.obtain();
		sourceElementAddress = sourceElement.get();
	}

	ASSERT_EQ(source.available(), 1u);

	IntPool copy(source);

	EXPECT_EQ(source.available(), 1u);
	EXPECT_EQ(copy.available(), 0u);

	{
		auto copiedElement = copy.obtain();

		EXPECT_NE(copiedElement.get(), sourceElementAddress);
		EXPECT_EQ(*copiedElement, 17);
	}

	source.setFactory([]() {
		return new int(23);
	});
	source.clear();
	copy.clear();

	{
		auto sourceElement = source.obtain();
		auto copiedElement = copy.obtain();

		EXPECT_EQ(*sourceElement, 23);
		EXPECT_EQ(*copiedElement, 17);
	}
}

TEST(PoolTest, PoolCopyAssignmentReplacesStateWithIndependentEmptyFactoryCopy)
{
	IntPool source([]() {
		return new int(31);
	});
	IntPool destination([]() {
		return new int(99);
	});

	{
		auto cached = destination.obtain();
		*cached = 84;
	}

	ASSERT_EQ(destination.available(), 1u);

	destination = source;

	EXPECT_EQ(destination.available(), 0u);
	EXPECT_EQ(source.available(), 0u);

	{
		auto sourceElement = source.obtain();
		auto destinationElement = destination.obtain();

		EXPECT_EQ(*sourceElement, 31);
		EXPECT_EQ(*destinationElement, 31);
		EXPECT_NE(sourceElement.get(), destinationElement.get());
	}

	source.setFactory([]() {
		return new int(47);
	});
	source.clear();
	destination.clear();

	{
		auto sourceElement = source.obtain();
		auto destinationElement = destination.obtain();

		EXPECT_EQ(*sourceElement, 47);
		EXPECT_EQ(*destinationElement, 31);
	}
}

TEST(PoolTest, PoolMoveTransfersExistingStateAndAvailableElements)
{
	IntPool source;
	int *elementAddress = nullptr;

	{
		auto element = source.obtain();
		elementAddress = element.get();
		*element = 64;
	}

	ASSERT_EQ(source.available(), 1u);

	IntPool destination(std::move(source));

	ASSERT_EQ(destination.available(), 1u);

	auto element = destination.obtain();

	EXPECT_EQ(element.get(), elementAddress);
	EXPECT_EQ(*element, 64);
}

TEST(PoolTest, LeaseCopyConstructsIndependentElementFromSamePool)
{
	int onObtainCount = 0;
	IntPool pool;

	auto first = pool.obtain([&](int &value) {
		++onObtainCount;
		value = 73;
	});

	auto second = first;

	EXPECT_NE(second.get(), first.get());
	EXPECT_EQ(*first, 73);
	EXPECT_EQ(*second, 73);
	EXPECT_EQ(onObtainCount, 1);

	*second = 91;

	EXPECT_EQ(*first, 73);
	EXPECT_EQ(*second, 91);
}

TEST(PoolTest, LeaseCopyAssignmentRecyclesPreviousDestinationAfterSuccessfulCopy)
{
	IntPool pool;

	auto source = pool.obtain();
	auto destination = pool.obtain();

	*source = 12;
	*destination = 48;

	int *previousDestination = destination.get();

	destination = source;

	EXPECT_NE(destination.get(), source.get());
	EXPECT_EQ(*source, 12);
	EXPECT_EQ(*destination, 12);
	ASSERT_EQ(pool.available(), 1u);

	auto recycled = pool.obtain();
	EXPECT_EQ(recycled.get(), previousDestination);
	EXPECT_EQ(*recycled, 48);
}

TEST(PoolTest, LeaseCopyAfterPoolDestructionThrows)
{
	IntPool::Lease source;

	{
		IntPool pool;
		source = pool.obtain();
		*source = 37;
	}

	EXPECT_THROW(
		{
			IntPool::Lease copy(source);
		},
		spk::Exception);

	EXPECT_EQ(*source, 37);
}

TEST(PoolTest, ThrowingLeaseCopyDiscardsNewElementAndWrapsCause)
{
	using Element = ThrowingCopyAssignableElement;
	using ElementPool = spk::Pool<Element>;

	ElementPool pool;

	auto source = pool.obtain();
	source->value = 27;
	source->throwOnCopy = true;

	auto destination = pool.obtain();
	destination->value = 84;

	Element *destinationAddress = destination.get();

	try
	{
		destination = source;
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &exception)
	{
		EXPECT_EQ(exception.message(), "Pool::Lease failed to copy its element");
		ASSERT_NE(exception.cause(), nullptr);

		try
		{
			std::rethrow_exception(exception.cause());
		} catch (const std::runtime_error &cause)
		{
			EXPECT_STREQ(cause.what(), "copy failed");
		} catch (...)
		{
			FAIL() << "Expected std::runtime_error cause";
		}
	}

	EXPECT_EQ(destination.get(), destinationAddress);
	EXPECT_EQ(destination->value, 84);
	EXPECT_EQ(pool.available(), 0u);
}

TEST(PoolTest, ConcurrentObtainAndRecycleIsSafe)
{
	spk::Pool<std::vector<int>> pool;
	constexpr std::size_t ThreadCount = 8;
	constexpr std::size_t IterationCount = 2000;

	std::vector<std::jthread> threads;
	for (std::size_t threadIndex = 0; threadIndex < ThreadCount; ++threadIndex)
	{
		threads.emplace_back([&] {
			for (std::size_t iteration = 0; iteration < IterationCount; ++iteration)
			{
				auto lease = pool.obtain([](std::vector<int> &value) {
					value.clear();
				});
				lease->push_back(42);
			}
		});
	}

	for (auto &thread : threads)
	{
		thread.join();
	}

	EXPECT_GT(pool.available(), 0u);
}
