#include "core/threading/task_group.hpp"
#include "core/threading/worker_pool.hpp"

#include <array>
#include <atomic>
#include <barrier>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

namespace
{
	using Answer = spk::Task<int>::Answer;
	using Routine = spk::Task<int>::Routine;
	constexpr std::array WorkerCounts{1u, 2u, 4u, 8u, 16u};

	Routine fanout(spk::WorkerPool &pool, std::size_t first, std::vector<std::atomic_uint> &executions)
	{
		spk::TaskGroup<int> group;
		for (std::size_t i = 0; i < 15; ++i)
		{
			group.add(pool.submit([&, index = first + i, value = static_cast<int>(i)] {
				executions[index].fetch_add(1, std::memory_order_relaxed);
				return value * 2;
			}));
		}
		auto answer = std::move(group).answer();
		const auto results = co_await answer;
		int sum = 0;
		for (const auto &result : results)
		{
			sum += result.get();
		}
		co_return sum;
	}

	Routine depth(spk::WorkerPool &pool, unsigned remaining, std::atomic_uint &leaves)
	{
		if (remaining == 0)
		{
			auto answer = pool.submit([&leaves] {
				++leaves;
				return 1;
			});
			co_return co_await answer;
		}
		co_return 1 + (co_await depth(pool, remaining - 1, leaves));
	}

	Routine repeated(const std::vector<Answer> &gates, std::vector<std::atomic_uint> &arrivals, std::atomic_uint &resumptions)
	{
		int sum = 0;
		for (std::size_t i = 0; i < gates.size(); ++i)
		{
			++arrivals[i];
			sum += co_await gates[i];
			++resumptions;
		}
		co_return sum;
	}

	Routine graphNode(spk::Task<void>::Answer start, std::vector<Answer> inputs, unsigned index, std::atomic_uint &executions)
	{
		co_await start;
		unsigned sum = index + 1;
		for (const auto &input : inputs)
		{
			sum = (sum + static_cast<unsigned>(co_await input)) % 100003u;
		}
		++executions;
		co_return static_cast<int>(sum);
	}

	struct FrameGuard
	{
		std::atomic_uint &destroyed;

		~FrameGuard()
		{
			++destroyed;
		}
	};

	Routine cancellable(Answer gate, std::atomic_uint &entered, std::atomic_uint &destroyed, std::atomic_uint &resumed)
	{
		FrameGuard guard{destroyed};
		++entered;
		const int result = co_await gate;
		++resumed;
		co_return result;
	}

	Routine failureFanout(spk::WorkerPool &pool, std::atomic_uint &children)
	{
		spk::TaskGroup<int> group;
		for (int i = 0; i < 15; ++i)
		{
			group.add(pool.submit([i, &children] {
				++children;
				if (i == 7)
				{
					throw std::runtime_error("injected child failure");
				}
				return i;
			}));
		}
		auto answer = std::move(group).answer();
		try
		{
			(void)co_await answer;
		} catch (const std::runtime_error &)
		{
			unsigned successful = 0;
			unsigned failed = 0;
			for (const auto &child : answer.answers())
			{
				successful += child.status() == spk::Task<int>::Status::Completed;
				failed += child.status() == spk::Task<int>::Status::Failed;
			}
			EXPECT_EQ(successful, 14u);
			EXPECT_EQ(failed, 1u);
			co_return 1;
		}
		co_return 0;
	}
}

TEST(WorkerPoolRoutineStressTest, ConcurrentProducersAndFifteenChildFanout)
{
	constexpr std::size_t Producers = 4;
	constexpr std::size_t ParentsPerProducer = 128;
	constexpr std::size_t ParentCount = Producers * ParentsPerProducer;
	for (const auto workers : WorkerCounts)
	{
		std::vector<std::atomic_uint> executions(ParentCount * 15);
		std::array<std::vector<Answer>, Producers> answers;
		spk::WorkerPool pool(workers);
		std::barrier start(static_cast<std::ptrdiff_t>(Producers));
		std::vector<std::jthread> producers;
		for (std::size_t producer = 0; producer < Producers; ++producer)
		{
			producers.emplace_back([&, producer] {
				auto &output = answers[producer];
				output.reserve(ParentsPerProducer);
				start.arrive_and_wait();
				for (std::size_t i = 0; i < ParentsPerProducer; ++i)
				{
					output.push_back(pool.submit(fanout(pool, (producer * ParentsPerProducer + i) * 15, executions)));
				}
			});
		}
		producers.clear();
		for (const auto &collection : answers)
		{
			ASSERT_EQ(collection.size(), ParentsPerProducer);
			for (const auto &answer : collection)
			{
				EXPECT_EQ(answer.get(), 210);
			}
		}
		for (const auto &count : executions)
		{
			EXPECT_EQ(count.load(), 1u);
		}
	}
}

TEST(WorkerPoolRoutineStressTest, DeepComposedRoutinesPreserveFrames)
{
	constexpr unsigned Depth = 128;
	constexpr unsigned RootCount = 128;
	for (const auto workers : {1u, 4u, 16u})
	{
		std::atomic_uint leaves = 0;
		spk::WorkerPool pool(workers);
		std::vector<Answer> answers;
		for (unsigned i = 0; i < RootCount; ++i)
		{
			answers.push_back(pool.submit(depth(pool, Depth, leaves)));
		}
		for (const auto &answer : answers)
		{
			EXPECT_EQ(answer.get(), Depth + 1);
		}
		EXPECT_EQ(leaves.load(), RootCount);
	}
}

TEST(WorkerPoolRoutineStressTest, CompletionAcrossPoolsAndRepeatedSuspensions)
{
	constexpr unsigned GateCount = 32;
	constexpr unsigned WaiterCount = 256;
	std::vector<spk::Task<int>> tasks(GateCount);
	std::vector<std::atomic_uint> arrivals(GateCount);
	std::vector<Answer> gates;
	std::atomic_uint resumptions = 0;
	for (const auto &task : tasks)
	{
		gates.push_back(task.answer());
	}
	spk::WorkerPool first(1);
	spk::WorkerPool second(4);
	std::vector<Answer> waiters;
	for (unsigned i = 0; i < WaiterCount; ++i)
	{
		auto &pool = i % 2 == 0 ? first : second;
		waiters.push_back(pool.submit(repeated(gates, arrivals, resumptions)));
	}
	const auto release = [&](unsigned firstGate) {
		for (unsigned i = firstGate; i < GateCount; i += 2)
		{
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
			while (arrivals[i].load() != WaiterCount && std::chrono::steady_clock::now() < deadline)
			{
				std::this_thread::yield();
			}
			EXPECT_EQ(arrivals[i].load(), WaiterCount);
			tasks[i].validate(static_cast<int>(i + 1));
		}
	};
	std::jthread producerA(release, 0u);
	std::jthread producerB(release, 1u);
	for (const auto &answer : waiters)
	{
		EXPECT_EQ(answer.get(), GateCount * (GateCount + 1) / 2);
	}
	EXPECT_EQ(resumptions.load(), WaiterCount * GateCount);
}

TEST(WorkerPoolRoutineStressTest, SeededDependencyGraphs)
{
	constexpr unsigned Nodes = 1024;
	for (const auto workers : WorkerCounts)
	{
		for (const auto seed : {0x1234u, 0xC0FFEEu, 0xBEEFu})
		{
			SCOPED_TRACE(::testing::Message() << "workers=" << workers << " seed=" << seed);
			std::mt19937 random(seed);
			spk::Task<void> start;
			std::vector<std::atomic_uint> executions(Nodes);
			std::vector<int> reference;
			std::vector<Answer> answers;
			spk::WorkerPool pool(workers);
			for (unsigned i = 0; i < Nodes; ++i)
			{
				std::vector<Answer> dependencies;
				unsigned expected = i + 1;
				if (i != 0)
				{
					for (unsigned edge = 0; edge < 3; ++edge)
					{
						const unsigned parent = random() % i;
						dependencies.push_back(answers[parent]);
						expected = (expected + static_cast<unsigned>(reference[parent])) % 100003u;
					}
				}
				reference.push_back(static_cast<int>(expected));
				answers.push_back(pool.submit(graphNode(start.answer(), std::move(dependencies), i, executions[i])));
			}
			start.validate();
			for (unsigned i = 0; i < Nodes; ++i)
			{
				EXPECT_EQ(answers[i].get(), reference[i]);
				EXPECT_EQ(executions[i].load(), 1u);
			}
		}
	}
}

TEST(WorkerPoolRoutineStressTest, ShutdownRacesWithExternalCompletion)
{
	constexpr unsigned WaiterCount = 128;
	for (unsigned round = 0; round < 32; ++round)
	{
		spk::Task<int> racingGate;
		spk::Task<int> lateGate;
		std::atomic_uint entered = 0;
		std::atomic_uint destroyed = 0;
		std::atomic_uint resumed = 0;
		std::vector<Answer> answers;
		auto pool = std::make_unique<spk::WorkerPool>(round % 2 == 0 ? 1u : 4u);
		for (unsigned i = 0; i < WaiterCount; ++i)
		{
			answers.push_back(pool->submit(cancellable(i % 2 == 0 ? racingGate.answer() : lateGate.answer(), entered, destroyed, resumed)));
		}
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
		while (entered.load() != WaiterCount && std::chrono::steady_clock::now() < deadline)
		{
			std::this_thread::yield();
		}
		ASSERT_EQ(entered.load(), WaiterCount);
		std::barrier start(2);
		std::jthread completer([&] {
			start.arrive_and_wait();
			racingGate.validate(42);
		});
		start.arrive_and_wait();
		pool.reset();
		completer.join();
		lateGate.validate(42);
		unsigned completed = 0;
		for (unsigned i = 0; i < WaiterCount; ++i)
		{
			const auto &answer = answers[i];
			if (answer.status() == spk::Task<int>::Status::Completed)
			{
				EXPECT_EQ(i % 2, 0u);
				EXPECT_EQ(answer.get(), 42);
				++completed;
			}
			else
			{
				ASSERT_EQ(answer.status(), spk::Task<int>::Status::Failed);
				EXPECT_THROW((void)answer.get(), spk::Exception);
			}
		}
		EXPECT_EQ(destroyed.load(), WaiterCount);
		EXPECT_EQ(resumed.load(), completed);
	}
}

TEST(WorkerPoolRoutineStressTest, ThousandsOfChildrenSettleDespiteFailures)
{
	constexpr unsigned Parents = 256;
	for (const auto workers : {1u, 4u, 16u})
	{
		std::atomic_uint children = 0;
		spk::WorkerPool pool(workers);
		std::vector<Answer> answers;
		for (unsigned i = 0; i < Parents; ++i)
		{
			answers.push_back(pool.submit(failureFanout(pool, children)));
		}
		for (const auto &answer : answers)
		{
			EXPECT_EQ(answer.get(), 1);
		}
		EXPECT_EQ(children.load(), Parents * 15);
		EXPECT_EQ(pool.submit([] {
						  return 42;
					  })
					  .get(),
				  42);
	}
}
