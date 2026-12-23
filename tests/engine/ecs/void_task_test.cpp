#include "engine/ecs/services.hpp"
#include "core/threading/task_group.hpp"
#include "core/threading/worker_pool.hpp"
#include <future>
#include <gtest/gtest.h>

TEST(WorkerPoolService, ConfiguresBeforeFirstUseAndSharesAcrossThreads)
{
	EXPECT_THROW(spk::Services::setWorkerCount(0), spk::Exception);
	spk::Services::setWorkerCount(4);
	auto other = std::async(std::launch::async, [] {
		return &spk::Services::workerPool();
	});
	auto &pool = spk::Services::workerPool();
	EXPECT_EQ(other.get(), &pool);
	EXPECT_EQ(pool.workerCount(), 4u);
	EXPECT_THROW(spk::Services::setWorkerCount(2), spk::Exception);
}

TEST(VoidTask, SharedFailureAndSuccessfulSiblingsSurvivePoolShutdown)
{
	spk::TaskGroup<void> group;
	std::atomic_int calls = 0;
	spk::Task<void> failed;
	auto observer = failed.answer();
	{
		spk::WorkerPool pool(2);
		group.add(pool.submit(std::move(failed), [] {
			throw std::logic_error("failed");
		}));
		for (int i = 0; i < 32; ++i)
		{
			group.add(pool.submit([&] {
				++calls;
			}));
		}
	}
	auto result = std::move(group).answer();
	EXPECT_THROW((void)result.get(), std::logic_error);
	EXPECT_THROW(observer.get(), std::logic_error);
	EXPECT_EQ(calls.load(), 32);
	EXPECT_NO_THROW(result.at(1).get());
}

TEST(VoidTask, EmptyGroupCompletes)
{
	EXPECT_TRUE(spk::TaskGroup<void>().answer().get().empty());
}
