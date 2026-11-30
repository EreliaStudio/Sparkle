#include "threading/task_group.hpp"
#include "threading/worker_pool.hpp"

#include <atomic>
#include <gtest/gtest.h>
#include <latch>
#include <stdexcept>
#include <vector>

namespace
{
	spk::Routine<int> nested(spk::WorkerPool &pool, int value)
	{
		auto child = pool.submit([value] {
			return value * 2;
		});
		co_return co_await child;
	}

	spk::Routine<int> external(spk::Task<int>::Answer answer, std::atomic_int &resumptions)
	{
		const auto result = co_await answer;
		++resumptions;
		co_return result;
	}

	spk::Routine<void> grouped(spk::WorkerPool &pool, std::atomic_int &count)
	{
		spk::TaskGroup<void> group;
		for (int i = 0; i < 10; ++i)
		{
			group.add(pool.submit([&count] {
				++count;
			}));
		}
		(void)co_await std::move(group).answer();
		co_return;
	}

	spk::Routine<int> failed(spk::WorkerPool &pool)
	{
		auto child = pool.submit([]() -> int {
			throw std::runtime_error("child failed");
		});
		co_return co_await child;
	}
}

TEST(WorkerPoolRoutine, SingleWorkerRunsNestedJob)
{
	spk::WorkerPool pool(1);
	EXPECT_EQ(pool.submit(nested(pool, 21)).get(), 42);
}

TEST(WorkerPoolRoutine, SaturatedPoolAndRepeatedWakeups)
{
	for (const auto workers : {1u, 2u, 4u, 8u, 16u})
	{
		spk::WorkerPool pool(workers);
		std::vector<spk::Task<int>::Answer> answers;
		for (int i = 0; i < 128; ++i)
		{
			answers.push_back(pool.submit(nested(pool, i)));
		}
		for (int i = 0; i < 128; ++i)
		{
			EXPECT_EQ(answers[i].get(), i * 2);
		}
	}
}

TEST(WorkerPoolRoutine, GroupWaitReleasesSingleWorker)
{
	spk::WorkerPool pool(1);
	std::atomic_int count = 0;
	pool.submit(grouped(pool, count)).get();
	EXPECT_EQ(count, 10);
}

TEST(WorkerPoolRoutine, AlreadyCompletedAnswer)
{
	spk::WorkerPool pool(1);
	spk::Task<int> task;
	task.validate(7);
	std::atomic_int resumptions = 0;
	EXPECT_EQ(pool.submit(external(task.answer(), resumptions)).get(), 7);
	EXPECT_EQ(resumptions, 1);
}

TEST(WorkerPoolRoutine, ExternalCompletionAndExactlyOnceResume)
{
	spk::WorkerPool pool(1);
	spk::Task<int> task;
	std::atomic_int resumptions = 0;
	auto result = pool.submit(external(task.answer(), resumptions));
	pool.submit([] {}).get();
	EXPECT_EQ(result.status(), spk::Task<int>::Status::Pending);
	task.validate(11);
	EXPECT_EQ(result.get(), 11);
	EXPECT_EQ(resumptions, 1);
}

TEST(WorkerPoolRoutine, PropagatesFailure)
{
	spk::WorkerPool pool(1);
	EXPECT_THROW((void)pool.submit(failed(pool)).get(), std::runtime_error);
	EXPECT_EQ(pool.submit([] { return 5; }).get(), 5);
}

TEST(WorkerPoolRoutine, DestructionSettlesSuspendedAnswer)
{
	spk::Task<int> task;
	std::atomic_int resumptions = 0;
	auto result = [&] {
		spk::WorkerPool pool(1);
		auto answer = pool.submit(external(task.answer(), resumptions));
		pool.submit([] {}).get();
		return answer;
	}();
	EXPECT_EQ(result.status(), spk::Task<int>::Status::Failed);
	EXPECT_THROW((void)result.get(), spk::Exception);
	task.validate(3);
	EXPECT_EQ(resumptions, 0);
}

TEST(WorkerPoolRoutine, CallableReturningCoroutineUsesSameSubmissionPath)
{
	spk::WorkerPool pool(1);
	auto answer = pool.submit([&pool, value = 21]() -> spk::Routine<int> {
		auto child = pool.submit([value] {
			return value * 2;
		});
		co_return co_await child;
	});
	EXPECT_EQ(answer.get(), 42);
}

TEST(WorkerPoolRoutine, ComposedRoutineSuspendsWithoutExtraWorker)
{
	spk::WorkerPool pool(1);
	auto answer = pool.submit([&pool]() -> spk::Routine<int> {
		co_return (co_await nested(pool, 20)) + 2;
	});
	EXPECT_EQ(answer.get(), 42);
}

TEST(WorkerPoolRoutine, PreparedTaskSupportsSuspension)
{
	spk::WorkerPool pool(1);
	spk::Task<int> task;
	auto answer = task.answer();
	auto submitted = pool.submit(std::move(task), nested(pool, 21));
	EXPECT_EQ(answer.get(), 42);
	EXPECT_EQ(submitted.get(), 42);
}
