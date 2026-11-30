#pragma once
#include "system/services.hpp"
#include <map>
#include <optional>

namespace spk::World
{
	class GenerationState
	{
	public:
		using Mask = std::uint64_t;
		using Answer = Task<void>::Answer;

	private:
		std::mutex _mutex;
		Mask _completed = 0;
		std::map<Mask, Answer> _pending;

		void _release(Mask mask, bool completed)
		{
			const std::scoped_lock lock(_mutex);
			if (completed)
			{
				_completed |= mask;
			}
			_pending.erase(mask);
		}

	public:
		bool hasMask(Mask mask)
		{
			const std::scoped_lock lock(_mutex);
			return (_completed & mask) == mask;
		}

		template <typename F>
		std::optional<Answer> request(Mask mask, bool asynchronous, F compute)
		{
			std::unique_lock lock(_mutex);
			if ((_completed & mask) == mask)
			{
				return std::nullopt;
			}
			if (auto it = _pending.find(mask); it != _pending.end())
			{
				return it->second;
			}
			auto task = std::make_shared<Task<void>>();
			auto answer = task->answer();
			_pending.emplace(mask, answer);
			lock.unlock();
			try
			{
				auto run = [this, mask, task, compute = std::move(compute)]() mutable {
					try
					{
						compute();
						_release(mask, true);
						task->validate();
					} catch (...)
					{
						_release(mask, false);
						task->fail(std::current_exception());
					}
				};
				if (asynchronous)
				{
					(void)Services::workerPool().submit(std::move(run));
				}
				else
				{
					run();
				}
			} catch (...)
			{
				_release(mask, false);
				task->fail(std::current_exception());
			}
			return answer;
		}
	};
}
