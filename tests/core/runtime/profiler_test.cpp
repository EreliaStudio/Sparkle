#include <gtest/gtest.h>

#include <chrono>
#include <stdexcept>
#include <thread>
#include <vector>

#include "core/threading/worker_pool.hpp"

#include "core/runtime/profiler.hpp"

namespace
{
	using namespace std::chrono_literals;

	TEST(ProfilerStatisticTest, TracksSummaryAndConfiguredAggregates)
	{
		spk::Profiler::Statistic<int> statistic;

		const auto &histogram = statistic.histogram(10);
		const auto &rolling = statistic.rollingStatistic(std::size_t{2});

		statistic.insert(5);
		statistic.insert(15);
		statistic.insert(25);

		EXPECT_EQ(statistic.nbSample(), 3);
		EXPECT_EQ(statistic.average(), 15);
		EXPECT_EQ(statistic.min(), 5);
		EXPECT_EQ(statistic.max(), 25);

		ASSERT_EQ(histogram.nbSample(), 3);
		EXPECT_EQ(histogram.buckets().at(0).count, 1);
		EXPECT_EQ(histogram.buckets().at(1).count, 1);
		EXPECT_EQ(histogram.buckets().at(2).count, 1);

		EXPECT_EQ(rolling.nbSample(), 2);
		EXPECT_EQ(rolling.average(), 20);
		EXPECT_EQ(rolling.min(), 15);
		EXPECT_EQ(rolling.max(), 25);
	}

	TEST(ProfilerStatisticTest, ConstAggregateLookupRejectsUnknownConfiguration)
	{
		spk::Profiler::Statistic<int> statistic;
		const auto &constStatistic = statistic;

		EXPECT_THROW(
			{ (void)constStatistic.histogram(10); },
			spk::Exception);
		EXPECT_THROW(
			{ (void)constStatistic.rollingStatistic(std::size_t{2}); },
			spk::Exception);
	}

	TEST(ProfilerStatisticTest, RollingWindowUsesSampleCountForDurationAndFloatingValues)
	{
		spk::Profiler::Statistic<std::chrono::milliseconds> duration;
		EXPECT_EQ(duration.average(), 0ms);
		const auto &rolling = duration.rollingStatistic(2);
		duration.insert(2ms);
		EXPECT_EQ(duration.average(), 2ms);
		duration.insert(4ms);
		duration.insert(6ms);
		EXPECT_EQ(duration.average(), 4ms);
		EXPECT_EQ(rolling.average(), 5ms);
		EXPECT_EQ(&std::as_const(duration).rollingStatistic(2), &rolling);

		spk::Profiler::Statistic<double> floating;
		const auto &window = floating.rollingStatistic(2);
		floating.insert(0.5);
		floating.insert(1.5);
		floating.insert(3.5);
		EXPECT_DOUBLE_EQ(window.average(), 2.5);
		EXPECT_EQ(&std::as_const(floating).rollingStatistic(2), &window);
	}

	TEST(ProfilerTest, MeasurementIdentifiersAreStableAndMeasurementsAreReused)
	{
		spk::Profiler profiler;

		auto &first = profiler.gaugeMeasurement<int>("requests");
		auto &second = profiler.gaugeMeasurement<int>("requests");

		EXPECT_EQ(&first, &second);
		EXPECT_EQ(first.identifier(), "requests");
	}

	TEST(ProfilerTest, IdentifierCannotBeReusedByAnotherMeasurementType)
	{
		spk::Profiler profiler;
		(void)profiler.gaugeMeasurement<int>("shared");

		EXPECT_THROW(
			{ (void)profiler.sampleMeasurement<int>("shared"); },
			spk::Exception);
		EXPECT_THROW(
			{ (void)profiler.gaugeMeasurement<double>("shared"); },
			spk::Exception);
	}

	TEST(ProfilerTest, GaugeFeedsHistoricalStatistics)
	{
		spk::Profiler profiler;
		auto &gauge = profiler.gaugeMeasurement<int>("connections");

		gauge.insert(8);
		gauge.insert(2);
		gauge.insert(5);

		EXPECT_EQ(gauge.stats().nbSample(), 3);
		EXPECT_EQ(gauge.stats().average(), 5);
		EXPECT_EQ(gauge.stats().min(), 2);
		EXPECT_EQ(gauge.stats().max(), 8);
	}

	TEST(ProfilerTest, SampleMeasurementFeedsItsStatistics)
	{
		spk::Profiler profiler;
		auto &sample = profiler.sampleMeasurement<int>("queue-size");
		(void)sample.stats().histogram(10);
		(void)sample.stats().rollingStatistic(std::size_t{2});

		sample.add(3);
		sample.add(7);
		sample.add(11);

		EXPECT_EQ(sample.stats().average(), 7);
		EXPECT_EQ(sample.stats().min(), 3);
		EXPECT_EQ(sample.stats().max(), 11);
		EXPECT_EQ(sample.stats().histogram(10).nbSample(), 3);
		EXPECT_EQ(sample.stats().rollingStatistic(std::size_t{2}).average(), 9);
	}

	TEST(ProfilerTest, TimeMeasurementEnforcesStartStopLifecycle)
	{
		spk::Profiler profiler;
		auto &measurement = profiler.timeMeasurement("frame");

		EXPECT_FALSE(measurement.isRunning());
		EXPECT_THROW(measurement.stop(), spk::Exception);

		measurement.start();
		EXPECT_TRUE(measurement.isRunning());
		EXPECT_THROW(measurement.start(), spk::Exception);
		const auto beforeStop = measurement.stats().nbSample();
		measurement.stop();

		EXPECT_FALSE(measurement.isRunning());
		EXPECT_EQ(measurement.stats().nbSample(), beforeStop + 1);
		EXPECT_GE(measurement.stats().average(), spk::Profiler::TimeMeasurement::Duration::zero());
	}

	TEST(ProfilerTest, TimeMeasurementScopeStopsOnLeavingScope)
	{
		spk::Profiler profiler;
		auto &measurement = profiler.timeMeasurement("scoped-frame");

		{
			spk::Profiler::TimeMeasurement::Scope scope(measurement);
			EXPECT_TRUE(measurement.isRunning());
		}

		EXPECT_FALSE(measurement.isRunning());
		EXPECT_EQ(measurement.stats().nbSample(), 1);
	}

	TEST(ProfilerTest, TimeMeasurementPauseResumeAccumulatesOneSample)
	{
		spk::Profiler profiler;
		auto &measurement = profiler.timeMeasurement("manual");
		const auto start = spk::Chronometer::Clock::now();
		{
			spk::Profiler::TimeMeasurement::Scope scope(measurement);
			std::this_thread::sleep_for(2ms);
			scope.pause();
			scope.pause();
			EXPECT_FALSE(scope.isRunning());
			EXPECT_EQ(measurement.summary().nbSample, 0u);
			std::this_thread::sleep_for(30ms);
			scope.resume();
			scope.resume();
			std::this_thread::sleep_for(2ms);
			scope.pause();
		}
		EXPECT_EQ(measurement.summary().nbSample, 1u);
		EXPECT_GE(measurement.summary().total, 4ms);
		EXPECT_GE(spk::Chronometer::Clock::now() - start - measurement.summary().total, 30ms);
	}

	TEST(ProfilerTest, TimeMeasurementConcurrentScopesAndSnapshots)
	{
		spk::Profiler profiler;
		auto &measurement = profiler.timeMeasurement("shared");
		{
			std::vector<std::jthread> workers;
			for (int i = 0; i < 4; ++i)
			{
				workers.emplace_back([&] {
					for (int sample = 0; sample < 100; ++sample)
					{
						spk::Profiler::TimeMeasurement::Scope scope(measurement);
						(void)measurement.summary();
					}
				});
			}
		}
		EXPECT_EQ(profiler.timeMeasurementSummaries().at("shared").nbSample, 400u);
	}

	TEST(ProfilerTest, TimeMeasurementScopeCanSuspendInRoutine)
	{
		spk::Profiler profiler;
		auto &measurement = profiler.timeMeasurement("routine");
		spk::Task<void> gate;
		spk::WorkerPool pool(1);
		auto answer = pool.submit([&]() -> spk::Task<void>::Routine {
			spk::Profiler::TimeMeasurement::Scope scope(measurement);
			scope.pause();
			co_await gate.answer();
			scope.resume();
		});
		pool.submit([&] {
				EXPECT_FALSE(measurement.isRunning());
				EXPECT_EQ(measurement.summary().nbSample, 0u);
			})
			.get();
		gate.validate();
		answer.get();
		EXPECT_EQ(measurement.summary().nbSample, 1u);
	}

	TEST(ProfilerTest, TimeMeasurementScopePublishesWhenUnwinding)
	{
		spk::Profiler profiler;
		auto &measurement = profiler.timeMeasurement("exception");
		EXPECT_THROW(
			{
				spk::Profiler::TimeMeasurement::Scope scope(measurement);
				scope.pause();
				throw std::runtime_error("failed");
			},
			std::runtime_error);
		EXPECT_FALSE(measurement.isRunning());
		EXPECT_EQ(measurement.summary().nbSample, 1u);
	}

	TEST(ProfilerTest, RateMeasurementRefreshesAfterPeriodAndResetsCurrentValue)
	{
		spk::Profiler profiler;
		auto &rate = profiler.rateMeasurement<int>("events", 1ms);

		rate.increment(3);
		std::this_thread::sleep_for(5ms);
		rate.increment(2);

		EXPECT_EQ(rate.stats().nbSample(), 1);
		EXPECT_EQ(rate.stats().average(), 3);
		EXPECT_EQ(rate.value(), 2);
	}

	TEST(ProfilerTest, RateMeasurementValidatesPeriodAndKeepsConfiguration)
	{
		spk::Profiler profiler;

		EXPECT_THROW(
			{
				(void)profiler.rateMeasurement<int>(
					"invalid",
					spk::Chronometer::Duration::zero());
			},
			spk::Exception);

		(void)profiler.rateMeasurement<int>("events", 1ms);
		EXPECT_THROW(
			{ (void)profiler.rateMeasurement<int>("events", 2ms); },
			spk::Exception);
	}

	TEST(ProfilerTest, DefaultProfilerIsSingleton)
	{
		EXPECT_EQ(&spk::Profiler::defaultProfiler(), &spk::Profiler::defaultProfiler());
	}
}
