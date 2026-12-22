#include "core/threading/task_group.hpp"
#include "core/threading/worker_pool.hpp"

#include <atomic>
#include <gtest/gtest.h>
#include <latch>
#include <stdexcept>
#include <vector>

namespace
{
	spk::Task<int>::Routine nested(spk::WorkerPool &pool, int value)
	{
		auto child = pool.submit([value] {
			return value * 2;
		});
		co_return co_await child;
	}

	spk::Task<int>::Routine external(spk::Task<int>::Answer answer, std::atomic_int &resumptions)
	{
		const auto result = co_await answer;
		++resumptions;
		co_return result;
	}

	spk::Task<void>::Routine grouped(spk::WorkerPool &pool, std::atomic_int &count)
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

	spk::Task<int>::Routine failed(spk::WorkerPool &pool)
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
	pool.submit([] {
		})
		.get();
	EXPECT_EQ(result.status(), spk::Task<int>::Status::Pending);
	task.validate(11);
	EXPECT_EQ(result.get(), 11);
	EXPECT_EQ(resumptions, 1);
}

TEST(WorkerPoolRoutine, PropagatesFailure)
{
	spk::WorkerPool pool(1);
	EXPECT_THROW((void)pool.submit(failed(pool)).get(), std::runtime_error);
	EXPECT_EQ(pool.submit([] {
					  return 5;
				  })
				  .get(),
			  5);
}

TEST(WorkerPoolRoutine, DestructionSettlesSuspendedAnswer)
{
	spk::Task<int> task;
	std::atomic_int resumptions = 0;
	auto result = [&] {
		spk::WorkerPool pool(1);
		auto answer = pool.submit(external(task.answer(), resumptions));
		pool.submit([] {
			})
			.get();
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
	auto answer = pool.submit([&pool, value = 21]() -> spk::Task<int>::Routine {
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
	auto answer = pool.submit([&pool]() -> spk::Task<int>::Routine {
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

TEST(WorkerPoolRoutine, BlockingWaitOnPendingAnswerFailsInsteadOfDeadlocking)
{
	spk::WorkerPool pool(1);
	spk::Task<int> task;
	auto answer = task.answer();
	auto blocked = pool.submit([answer] {
		return answer.get();
	});
	EXPECT_THROW((void)blocked.get(), spk::Exception);
	task.validate(9);
	EXPECT_EQ(pool.submit([answer] {
					  return answer.get();
				  })
				  .get(),
			  9);
}

TEST(WorkerPoolRoutine, TemporaryAnswersReturnOwnedValues)
{
	spk::WorkerPool pool(1);
	auto answer = pool.submit([&pool]() -> spk::Task<int>::Routine {
		const auto &value = co_await pool.submit([] {
			return 42;
		});
		co_return value;
	});
	EXPECT_EQ(answer.get(), 42);
}

TEST(WorkerPoolRoutine, TemporaryGroupAnswerReturnsOwnedCollection)
{
	spk::WorkerPool pool(1);
	auto answer = pool.submit([&pool]() -> spk::Task<int>::Routine {
		spk::TaskGroup<int> group;
		group.add(pool.submit([] {
			return 19;
		}));
		group.add(pool.submit([] {
			return 23;
		}));
		const auto results = co_await std::move(group).answer();
		co_return results[0].get() + results[1].get();
	});
	EXPECT_EQ(answer.get(), 42);
}

TEST(WorkerPoolRoutine, MoveOnlyResultCanBeAwaitedThroughNamedAnswer)
{
	spk::WorkerPool pool(1);
	auto answer = pool.submit([&pool]() -> spk::Task<int>::Routine {
		auto child = pool.submit([] {
			return std::make_unique<int>(42);
		});
		const auto &value = co_await child;
		co_return *value;
	});
	EXPECT_EQ(answer.get(), 42);
}

TEST(WorkerPoolRoutine, CompletionRacesAndMultipleWaiters)
{
	spk::WorkerPool pool(8);
	for (int round = 0; round < 128; ++round)
	{
		spk::Task<int> task;
		std::atomic_int resumptions = 0;
		std::vector<spk::Task<int>::Answer> answers;
		for (int i = 0; i < 8; ++i)
		{
			answers.push_back(pool.submit(external(task.answer(), resumptions)));
		}
		task.validate(round);
		for (const auto &answer : answers)
		{
			EXPECT_EQ(answer.get(), round);
		}
		EXPECT_EQ(resumptions, 8);
	}
}

TEST(WorkerPoolRoutine, GroupBlockingWaitIsRejectedInsideWorker)
{
	spk::WorkerPool pool(1);
	spk::Task<void> task;
	spk::TaskGroup<void> group;
	group.add(task.answer());
	auto answer = std::move(group).answer();
	auto blocked = pool.submit([answer] {
		answer.wait();
	});
	EXPECT_THROW(blocked.get(), spk::Exception);
	task.validate();
	EXPECT_NO_THROW(answer.wait());
}

TEST(WorkerPoolRoutine, FifteenChildrenCompleteWithSingleWorker)
{
	spk::WorkerPool pool(1);
	auto answer = pool.submit([&pool]() -> spk::Task<int>::Routine {
		spk::TaskGroup<int> group;
		for (int i = 0; i < 15; ++i)
		{
			group.add(pool.submit([i] {
				return i * 2;
			}));
		}
		auto groupAnswer = std::move(group).answer();
		const auto results = co_await groupAnswer;
		int total = 0;
		for (const auto &result : results)
		{
			total += result.get();
		}
		co_return total;
	});
	static_assert(std::same_as<decltype(answer), spk::Task<int>::Answer>);
	EXPECT_EQ(answer.get(), 210);
}

TEST(WorkerPoolRoutine, NestedRoutineWithDifferentResultTypes)
{
	spk::WorkerPool pool(1);
	auto answer = pool.submit([&pool]() -> spk::Task<void>::Routine {
		const int value = co_await nested(pool, 21);
		EXPECT_EQ(value, 42);
	});
	static_assert(std::same_as<decltype(answer), spk::Task<void>::Answer>);
	EXPECT_NO_THROW(answer.get());
}

namespace
{
	spk::Task<void>::Routine failAfterGate(spk::Task<void>::Answer gate)
	{
		co_await gate;
		throw std::runtime_error("nested failure after suspension");
	}

	spk::Task<void>::Routine forwardFailure(spk::Task<void>::Answer gate)
	{
		co_await failAfterGate(gate);
	}
}

TEST(WorkerPoolRoutine, NestedFailureSurvivesAnotherSuspension)
{
	spk::Task<void> first;
	spk::Task<void> second;
	std::atomic_bool caught = false;
	spk::WorkerPool pool(1);
	auto answer = pool.submit([&]() -> spk::Task<int>::Routine {
		std::exception_ptr failure;
		try
		{
			co_await forwardFailure(first.answer());
		} catch (...)
		{
			failure = std::current_exception();
			caught = true;
		}
		co_await second.answer();
		std::rethrow_exception(failure);
		co_return 0;
	});
	pool.submit([] {
		})
		.get();
	first.validate();
	pool.submit([] {
		})
		.get();
	EXPECT_TRUE(caught.load());
	second.validate();
	try
	{
		(void)answer.get();
		FAIL() << "Expected nested failure";
	} catch (const std::runtime_error &error)
	{
		EXPECT_STREQ(error.what(), "nested failure after suspension");
	}
}

TEST(WorkerPoolRoutine, PublishesCapturedFailureWithoutRethrow)
{
	spk::WorkerPool pool(1);
	spk::Task<void> gate;
	const auto failure = std::make_exception_ptr(std::runtime_error("captured failure"));
	auto answer = pool.submit([&]() -> spk::Task<int>::Routine {
		co_await gate.answer();
		co_return spk::Task<int>::Routine::Failure{failure};
	});
	pool.submit([] {
		})
		.get();
	EXPECT_EQ(answer.status(), spk::Task<int>::Status::Pending);
	gate.validate();
	answer.wait();
	ASSERT_EQ(answer.status(), spk::Task<int>::Status::Failed);
	EXPECT_EQ(answer.failure(), failure);
	try
	{
		(void)answer.get();
		FAIL() << "Expected captured failure";
	} catch (const std::runtime_error &error)
	{
		EXPECT_STREQ(error.what(), "captured failure");
	}

	spk::Task<void> second;
	auto named = pool.submit([&]() -> spk::Task<int>::Routine {
		co_await second.answer();
		const spk::Task<int>::Routine::Failure result(failure);
		EXPECT_EQ(result.cause, failure);
		co_return result;
	});
	pool.submit([] {
		})
		.get();
	EXPECT_EQ(named.status(), spk::Task<int>::Status::Pending);
	second.validate();
	named.wait();
	ASSERT_EQ(named.status(), spk::Task<int>::Status::Failed);
	EXPECT_EQ(named.failure(), failure);
	EXPECT_THROW((void)named.get(), std::runtime_error);
}

TEST(WorkerPoolRoutine, CallableAdapterPropagatesVoidFailure)
{
	spk::WorkerPool pool(1);
	spk::Task<void> gate;
	std::exception_ptr failure;
	auto answer = pool.submit([&]() -> spk::Task<void>::Routine {
		co_await gate.answer();
		try
		{
			throw std::runtime_error("void adapter failure");
		} catch (...)
		{
			failure = std::current_exception();
			throw;
		}
	});
	pool.submit([] {
		})
		.get();
	gate.validate();
	answer.wait();
	ASSERT_EQ(answer.status(), spk::Task<void>::Status::Failed);
	ASSERT_NE(failure, nullptr);
	try
	{
		answer.get();
		FAIL() << "Expected void adapter failure";
	} catch (const std::runtime_error &error)
	{
		EXPECT_STREQ(error.what(), "void adapter failure");
	}
}
