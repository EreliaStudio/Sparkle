#pragma once

#include <chrono>
#include <optional>

namespace spk
{
	class Chronometer
	{
	public:
		using Clock = std::chrono::steady_clock;
		using TimePoint = Clock::time_point;
		using Duration = Clock::duration;

	private:
		std::optional<TimePoint> _startingTime;
		Duration _savedDuration = Duration::zero();

	public:
		Chronometer() = default;

		bool isRunning() const
		{
			return _startingTime.has_value();
		}

		void reset()
		{
			_savedDuration = Duration::zero();
			if (isRunning())
			{
				_startingTime = Clock::now();
			}
		}

		void start()
		{
			if (isRunning())
			{
				return;
			}

			_startingTime = Clock::now();
		}

		[[nodiscard]] Duration stop()
		{
			if (isRunning())
			{
				_savedDuration += currentElapsedTime();
				_startingTime.reset();
			}

			return _savedDuration;
		}

		[[nodiscard]] Duration currentElapsedTime() const
		{
			if (!isRunning())
			{
				return Duration::zero();
			}

			return Clock::now() - *_startingTime;
		}

		[[nodiscard]] Duration elapsedTime() const
		{
			return _savedDuration + currentElapsedTime();
		}
	};
}
