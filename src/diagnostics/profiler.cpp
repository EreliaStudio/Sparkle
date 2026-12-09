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
		resume();
	}

	void Profiler::TimeMeasurement::Scope::pause()
	{
		if (_chronometer.isRunning())
		{
			(void)_chronometer.stop();
			_measurement._activeScopes.fetch_sub(1, std::memory_order_relaxed);
		}
	}

	void Profiler::TimeMeasurement::Scope::resume()
	{
		if (!_chronometer.isRunning())
		{
			_measurement._activeScopes.fetch_add(1, std::memory_order_relaxed);
			_chronometer.start();
		}
	}

	bool Profiler::TimeMeasurement::Scope::isRunning() const
	{
		return _chronometer.isRunning();
	}

	Profiler::TimeMeasurement::Scope::~Scope() noexcept
	{
		pause();
		try
		{
			const std::scoped_lock lock(_measurement._mutex);
			_measurement._stats.insert(_chronometer.elapsedTime());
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
		const std::scoped_lock lock(_mutex);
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
		const std::scoped_lock lock(_mutex);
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
		const std::scoped_lock lock(_mutex);
		return _running || _activeScopes.load(std::memory_order_relaxed) != 0;
	}

	Profiler::TimeMeasurement::Statistics &Profiler::TimeMeasurement::stats()
	{
		return _stats;
	}

	const Profiler::TimeMeasurement::Statistics &Profiler::TimeMeasurement::stats() const
	{
		return _stats;
	}

	Profiler::TimeMeasurement::Summary Profiler::TimeMeasurement::summary() const
	{
		const std::scoped_lock lock(_mutex);
		return {_stats.total(), _stats.average(), _stats.min(), _stats.max(), _stats.nbSample()};
	}

	Profiler::TimeMeasurementSummaries Profiler::timeMeasurementSummaries() const
	{
		const std::scoped_lock lock(_mutex);
		TimeMeasurementSummaries result;
		for (const auto *measurement : _measurements.timeMeasurements())
		{
			result.emplace(measurement->identifier(), measurement->summary());
		}
		return result;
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

	Profiler &Profiler::defaultProfiler()
	{
		static Profiler result;
		return result;
	}

}
