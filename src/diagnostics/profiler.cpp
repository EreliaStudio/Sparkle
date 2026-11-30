#include "diagnostics/profiler.hpp"

#include <exception>
#include <utility>

namespace spk
{
	Profiler::Measurement::Measurement(const Identifier &identifier) :
		_identifier(identifier)
	{
	}

	Profiler::Measurement::~Measurement() = default;

	const Profiler::Identifier &Profiler::Measurement::identifier() const
	{
		return _identifier;
	}

	Profiler::TimeMeasurement::Scope::Scope(TimeMeasurement &measurement) :
		_measurement(measurement)
	{
		try
		{
			_measurement.start();
		} catch (...)
		{
			throw spk::Exception(
				"Exception while creating a TimeMeasurement::Scope",
				std::current_exception());
		}
	}

	Profiler::TimeMeasurement::Scope::~Scope() noexcept
	{
		try
		{
			if (_measurement.isRunning() == true)
			{
				_measurement.stop();
			}
		} catch (...)
		{
		}
	}

	Profiler::TimeMeasurement::TimeMeasurement(const Identifier &identifier) :
		Measurement(identifier)
	{
	}

	void Profiler::TimeMeasurement::start()
	{
		if (_running == true)
		{
			throw spk::Exception("TimeMeasurement already started");
		}

		_chronometer.reset();
		_chronometer.start();
		_running = true;
	}

	void Profiler::TimeMeasurement::stop()
	{
		if (_running == false)
		{
			throw spk::Exception("TimeMeasurement isn't running");
		}

		const Duration elapsedTime = _chronometer.stop();
		_running = false;

		_stats.insert(elapsedTime);
	}

	bool Profiler::TimeMeasurement::isRunning() const
	{
		return _running;
	}

	Profiler::TimeMeasurement::Statistics &Profiler::TimeMeasurement::stats()
	{
		return _stats;
	}

	const Profiler::TimeMeasurement::Statistics &Profiler::TimeMeasurement::stats() const
	{
		return _stats;
	}

	Profiler::RoutineTimeMeasurement::Execution &Profiler::RoutineTimeMeasurement::Scope::_currentExecution()
	{
		if (Execution::current == nullptr)
		{
			throw spk::Exception("RoutineTimeMeasurement requires a running WorkerPool routine");
		}
		return *Execution::current;
	}

	Profiler::RoutineTimeMeasurement::Scope::Scope(RoutineTimeMeasurement &measurement) :
		_measurement(measurement),
		_execution(_currentExecution()),
		_start(Chronometer::Clock::now())
	{
		if (_execution.scopeCount++ == 0)
		{
			_execution.clock.start();
		}
		_activeStart = _execution.clock.elapsedTime();
	}

	Profiler::RoutineTimeMeasurement::Scope::~Scope() noexcept
	{
		const auto active = _execution.clock.elapsedTime() - _activeStart;
		const auto elapsed = Chronometer::Clock::now() - _start;
		if (--_execution.scopeCount == 0)
		{
			(void)_execution.clock.stop();
		}
		try
		{
			_measurement._record(active, elapsed);
		} catch (...)
		{
		}
	}

	Profiler::RoutineTimeMeasurement::RoutineTimeMeasurement(const Identifier &identifier) :
		Measurement(identifier)
	{
	}

	void Profiler::RoutineTimeMeasurement::_record(Duration active, Duration elapsed)
	{
		const std::scoped_lock lock(_mutex);
		_active.insert(active);
		_elapsed.insert(elapsed);
		_inactive.insert(elapsed - active);
	}

	Profiler::RoutineTimeMeasurement::Summary Profiler::RoutineTimeMeasurement::_summary(const Statistic<Duration> &statistic)
	{
		return Summary{statistic.average(), statistic.min(), statistic.max(), statistic.nbSample()};
	}

	Profiler::RoutineTimeMeasurement::Statistics Profiler::RoutineTimeMeasurement::stats() const
	{
		const std::scoped_lock lock(_mutex);
		return Statistics{_summary(_active), _summary(_elapsed), _summary(_inactive)};
	}

	Profiler::Measurement *Profiler::MeasurementCollection::find(
		const Identifier &identifier)
	{
		return this->template getElement<Measurement>(
			[&identifier](const Measurement *measurement) {
				return measurement->identifier() == identifier;
			});
	}

	Profiler::TimeMeasurement &Profiler::timeMeasurement(
		const Identifier &identifier)
	{
		return _measurement<TimeMeasurement>(identifier);
	}

	Profiler::RoutineTimeMeasurement &Profiler::routineTimeMeasurement(const Identifier &identifier)
	{
		return _measurement<RoutineTimeMeasurement>(identifier);
	}

	Profiler &Profiler::defaultProfiler()
	{
		static Profiler result;
		return result;
	}

}
