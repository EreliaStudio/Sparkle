#include "engine/world/generator.hpp"
#include "core/threading/worker_pool.hpp"
#include <array>
#include <chrono>
#include <future>
#include <gtest/gtest.h>
#include <latch>
#include <thread>
#include <vector>

namespace
{
	struct Data
	{
		struct Column
		{
			spk::World::GenerationState generation;
			int value = 0;
		};
		spk::Profiler generationProfiler;
		spk::Profiler &profiler() noexcept
		{
			return generationProfiler;
		}
		std::mutex mutex;
		std::map<spk::Vector2Int, Column> cache;
		Column &column(spk::Vector2Int coordinate)
		{
			std::scoped_lock lock(mutex);
			return cache[coordinate];
		}
		void flush()
		{
			cache.clear();
		}
	};
	using Base = spk::World::Generator<int, Data>;
	struct Recipe : Base
	{
		spk::Profiler &profiler() noexcept
		{
			return _data().profiler();
		}
		int _instantiateChunk(const spk::World::ChunkCoordinate &c, Data &data) override
		{
			return data.column({c.x, c.z}).value;
		}
	};
	template <class TPass>
	struct Probe : TPass
	{
		using Mask = Base::Mask;
		Mask output, inputs;
		Probe(Mask id, Mask deps = 0) :
			output(id),
			inputs(deps)
		{
		}
		Mask mask() const override
		{
			return output;
		}
		Mask dependencyMask() const override
		{
			return inputs;
		}
	};
	struct Column : Probe<Base::ColumnPass>
	{
		using Probe::Probe;
		using Function = std::function<spk::Task<void>::Routine(spk::Vector2Int, Context &)>;
		Function compute;
		std::atomic_int calls = 0;
		spk::Task<void>::Routine _applyColumn(const spk::Vector2Int &c, Context &context) override
		{
			++calls;
			if (compute)
			{
				co_await compute(c, context);
			}
			co_return;
		}
	};
	struct Chunk : Probe<Base::Pass>
	{
		using Probe::Probe;
		std::atomic_int calls = 0;
		spk::Task<void>::Routine apply(const spk::World::ChunkCoordinate &, Context &) override
		{
			++calls;
			co_return;
		}
	};

	TEST(GenerationDependencyTest, GlobalGenerationMeasurementIncludesSuspension)
	{
		using namespace std::chrono_literals;
		Recipe recipe;
		spk::Task<void> gate;
		std::promise<void> entered;
		auto ready = entered.get_future();
		auto &producer = recipe.addPass<Column>(1);
		producer.compute = [&](auto, auto &) -> spk::Task<void>::Routine {
			entered.set_value();
			co_await gate.answer();
		};
		spk::WorkerPool pool(1);
		auto &measurement = recipe.profiler().timeMeasurement(Base::GenerationMeasurement);
		auto answer = recipe.generateAsync(pool, {0, 0, 0});
		ready.wait();
		std::this_thread::sleep_for(10ms);
		EXPECT_EQ(measurement.summary().nbSample, 0u);
		gate.validate();
		ASSERT_TRUE(answer.get());
		EXPECT_EQ(measurement.summary().nbSample, 1u);
		EXPECT_GE(measurement.summary().total, 10ms);
		ASSERT_TRUE(recipe.generate({0, 1, 0}));
		EXPECT_EQ(measurement.summary().nbSample, 2u);
		EXPECT_EQ(producer.calls, 1);
	}

	TEST(GenerationDependencyTest, RejectsInvalidRegistrationAtomically)
	{
		Recipe recipe;
		recipe.addPass<Column>(3);
		EXPECT_THROW(recipe.addPass<Column>(0), spk::Exception);
		EXPECT_THROW(recipe.addPass<Column>(6), spk::Exception);
		EXPECT_THROW(recipe.addPass<Column>(4, 8), spk::Exception);
		EXPECT_THROW(recipe.insertPass<Column>(0, 4, 1), spk::Exception);
		recipe.addPass<Chunk>(4, 3);
		EXPECT_THROW(recipe.addPass<Column>(8, 4), spk::Exception);
		recipe.addPass<Chunk>(8, 5);
		EXPECT_TRUE(recipe.generate({}));
	}

	TEST(GenerationDependencyTest, SelectiveSpatialRequestRunsOnlyTransitiveProducersAndReusesColumnAcrossY)
	{
		Recipe recipe;
		auto &base = recipe.addPass<Column>(1);
		auto &unrelated = recipe.addPass<Column>(2);
		auto &middle = recipe.addPass<Column>(4, 1);
		auto &spatial = recipe.addPass<Column>(8, 4);
		spatial.compute = [](auto, auto &context) -> spk::Task<void>::Routine {
			const std::array coordinates{spk::Vector2Int{-2, 3}, spk::Vector2Int{-2, 3}};
			(void)co_await context.request(coordinates, 4);
			EXPECT_THROW((void)context.request(coordinates, 2), spk::Exception);
			EXPECT_THROW((void)context.request(coordinates, 8), spk::Exception);
		};
		auto &last = recipe.addPass<Chunk>(16, 8);
		ASSERT_TRUE(recipe.generate({0, 2, 0}));
		ASSERT_TRUE(recipe.generate({0, 3, 0}));
		EXPECT_EQ(base.calls, 2);
		EXPECT_EQ(middle.calls, 2);
		EXPECT_EQ(unrelated.calls, 1);
		EXPECT_EQ(spatial.calls, 1);
		EXPECT_EQ(last.calls, 2);
		recipe.flush();
		ASSERT_TRUE(recipe.generate({0, 2, 0}));
		EXPECT_EQ(base.calls, 4);
	}

	TEST(GenerationDependencyTest, ConcurrentRequestsShareFailureAndRetryAfterDescendantsSettle)
	{
		Recipe recipe;
		auto &producer = recipe.addPass<Column>(1);
		std::promise<void> entered, release;
		auto gate = release.get_future().share();
		std::atomic_bool fail = true;
		producer.compute = [&](auto c, auto &context) -> spk::Task<void>::Routine {
			if (c.x == 9 && fail.exchange(false))
			{
				entered.set_value();
				gate.wait();
				throw std::runtime_error("neighbor failure");
			}
			context.data().column(c).value = 7;
			co_return;
		};
		auto &consumer = recipe.addPass<Column>(2, 1);
		std::latch requested(2);
		consumer.compute = [&](auto, auto &context) -> spk::Task<void>::Routine {
			auto answer = context.request(spk::Vector2Int{9, 0}, 1);
			if (requested.try_wait() == false)
			{
				requested.count_down();
			}
			(void)co_await answer;
		};
		auto run = [&](int x) {
			return std::async(std::launch::async, [&, x] {
				return recipe.generate({x, 0, 0});
			});
		};
		auto a = run(0);
		auto b = run(1);
		entered.get_future().wait();
		requested.wait();
		EXPECT_THROW(recipe.flush(), spk::Exception);
		EXPECT_THROW(recipe.addPass<Chunk>(4), spk::Exception);
		release.set_value();
		for (auto *request : {&a, &b})
		{
			try
			{
				(void)request->get();
				FAIL() << "Expected shared generation failure";
			} catch (const spk::Exception &error)
			{
				EXPECT_EQ(error.message(), "Chunk generation failed");
				ASSERT_NE(error.cause(), nullptr);
				try
				{
					std::rethrow_exception(error.cause());
					FAIL() << "Expected original neighbor failure";
				} catch (const std::runtime_error &cause)
				{
					EXPECT_STREQ(cause.what(), "neighbor failure");
				}
			}
		}
		EXPECT_EQ(producer.calls, 3);
		ASSERT_EQ(recipe.generate({0, 0, 0}), 7);
		EXPECT_EQ(producer.calls, 4);
	}
}

TEST(GenerationDependencyTest, ExplicitPoolMakesProgressWithOneWorkerAndOverlappingColumns)
{
	Recipe recipe;
	auto &producer = recipe.addPass<Column>(1);
	producer.compute = [](auto c, auto &context) -> spk::Task<void>::Routine {
		context.data().column(c).value = 42;
		co_return;
	};
	auto &consumer = recipe.addPass<Column>(2, 1);
	consumer.compute = [](auto, auto &context) -> spk::Task<void>::Routine {
		(void)co_await context.request(spk::Vector2Int{9, 0}, 1);
	};
	spk::WorkerPool pool(1);
	auto first = recipe.generateAsync(pool, {0, 0, 0});
	auto second = recipe.generateAsync(pool, {1, 0, 0});
	EXPECT_EQ(first.get(), 42);
	EXPECT_EQ(second.get(), 42);
	EXPECT_EQ(producer.calls, 3);
	EXPECT_EQ(consumer.calls, 2);
	EXPECT_NO_THROW(recipe.flush());
}

TEST(GenerationDependencyTest, CancellationReleasesPendingStageAndExecution)
{
	Recipe recipe;
	spk::Task<void> gate;
	std::promise<void> entered;
	auto ready = entered.get_future();
	auto &producer = recipe.addPass<Column>(1);
	std::atomic_bool first = true;
	producer.compute = [&](auto c, auto &context) -> spk::Task<void>::Routine {
		if (first.exchange(false))
		{
			entered.set_value();
			co_await gate.answer();
		}
		context.data().column(c).value = 42;
	};
	auto abandoned = [&] {
		spk::WorkerPool pool(1);
		auto answer = recipe.generateAsync(pool, {0, 0, 0});
		EXPECT_EQ(ready.wait_for(std::chrono::seconds(5)), std::future_status::ready);
		pool.submit([] {
			})
			.get();
		return answer;
	}();
	EXPECT_THROW((void)abandoned.get(), spk::Exception);
	gate.validate();
	EXPECT_NO_THROW(recipe.flush());
	spk::WorkerPool pool(1);
	EXPECT_EQ(recipe.generateAsync(pool, {0, 0, 0}).get(), 42);
}

TEST(GenerationDependencyTest, FailedPassStillJoinsUnawaitedRequests)
{
	Recipe recipe;
	spk::Task<void> gate;
	std::promise<void> entered;
	auto ready = entered.get_future();
	auto &producer = recipe.addPass<Column>(1);
	producer.compute = [&](auto c, auto &context) -> spk::Task<void>::Routine {
		if (c.x == 9)
		{
			entered.set_value();
			co_await gate.answer();
		}
		context.data().column(c).value = 42;
	};
	auto &consumer = recipe.addPass<Column>(2, 1);
	consumer.compute = [](auto, auto &context) -> spk::Task<void>::Routine {
		(void)context.request(spk::Vector2Int{9, 0}, 1);
		throw spk::Exception("Injected failure after requesting neighbor");
		co_return;
	};
	spk::WorkerPool pool(1);
	auto answer = recipe.generateAsync(pool, {0, 0, 0});
	EXPECT_EQ(ready.wait_for(std::chrono::seconds(5)), std::future_status::ready);
	pool.submit([] {
		})
		.get();
	EXPECT_EQ(answer.status(), spk::Task<std::optional<int>>::Status::Pending);
	EXPECT_THROW(recipe.flush(), spk::Exception);
	gate.validate();
	try
	{
		(void)answer.get();
		FAIL() << "Expected injected generation failure";
	} catch (const spk::Exception &error)
	{
		EXPECT_EQ(error.message(), "Injected failure after requesting neighbor");
	}
	EXPECT_NO_THROW(recipe.flush());
}

TEST(GenerationDependencyStressTest, OverlappingSpatialDependenciesAreComputedExactlyOnce)
{
	constexpr int Width = 12;
	constexpr int Height = 4;
	for (const auto workers : {1u, 2u, 4u, 8u, 16u})
	{
		Recipe recipe;
		auto &producer = recipe.addPass<Column>(1);
		producer.compute = [](auto c, auto &context) -> spk::Task<void>::Routine {
			context.data().column(c).value = c.x * 17 + c.y * 31 + 1000;
			co_return;
		};
		auto &consumer = recipe.addPass<Column>(2, 1);
		consumer.compute = [](auto c, auto &context) -> spk::Task<void>::Routine {
			const std::array neighbors{
				spk::Vector2Int{c.x - 1, c.y},
				spk::Vector2Int{c.x + 1, c.y},
				spk::Vector2Int{c.x, c.y - 1},
				spk::Vector2Int{c.x, c.y + 1}};
			(void)co_await context.request(neighbors, 1);
			for (const auto &neighbor : neighbors)
			{
				EXPECT_EQ(context.data().column(neighbor).value, neighbor.x * 17 + neighbor.y * 31 + 1000);
			}
		};
		auto &chunk = recipe.addPass<Chunk>(4, 2);
		spk::WorkerPool pool(workers);
		for (int round = 0; round < 2; ++round)
		{
			recipe.flush();
			producer.calls = 0;
			consumer.calls = 0;
			chunk.calls = 0;
			std::vector<spk::Task<std::optional<int>>::Answer> answers;
			for (int y = 0; y < Height; ++y)
			{
				for (int x = 0; x < Width; ++x)
				{
					for (int z = 0; z < Width; ++z)
					{
						answers.push_back(recipe.generateAsync(pool, {x, y, z}));
					}
				}
			}
			std::size_t index = 0;
			for (int y = 0; y < Height; ++y)
			{
				for (int x = 0; x < Width; ++x)
				{
					for (int z = 0; z < Width; ++z)
					{
						EXPECT_EQ(answers[index++].get(), x * 17 + z * 31 + 1000);
					}
				}
			}
			EXPECT_EQ(producer.calls, Width * Width + 4 * Width);
			EXPECT_EQ(consumer.calls, Width * Width);
			EXPECT_EQ(chunk.calls, Width * Width * Height);
		}
		EXPECT_NO_THROW(recipe.flush());
	}
}
