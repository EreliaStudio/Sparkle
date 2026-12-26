#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>

#include "core/threading/worker_pool.hpp"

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

		struct Reservation
		{
			GenerationState &state;
			Mask mask;
			std::shared_ptr<void> lifetime;
			Task<void> task;
			bool registered = false;

			Reservation(GenerationState &owner, Mask output, std::shared_ptr<void> execution) :
				state(owner),
				mask(output),
				lifetime(std::move(execution))
			{
			}

			void settle(std::exception_ptr failure = {}) noexcept
			{
				if (!registered)
				{
					return;
				}
				registered = false;
				state._release(mask, !failure);
				lifetime.reset();
				if (failure)
				{
					task.fail(std::move(failure));
				}
				else
				{
					task.validate();
				}
			}

			~Reservation()
			{
				if (registered)
				{
					settle(std::make_exception_ptr(Exception("Generation dependency was abandoned")));
				}
			}
		};

		template <typename F>
		static Task<void>::Routine _run(std::shared_ptr<Reservation> reservation, std::optional<F> operation)
		{
			std::exception_ptr failure;
			try
			{
				if constexpr (std::is_void_v<std::invoke_result_t<F &>>)
				{
					std::invoke(*operation);
				}
				else
				{
					co_await std::invoke(*operation);
				}
			} catch (...)
			{
				failure = std::current_exception();
			}
			operation.reset();
			reservation->settle(failure);
			co_return;
		}

	public:
		bool hasMask(Mask mask)
		{
			const std::scoped_lock lock(_mutex);
			return (_completed & mask) == mask;
		}

		template <typename F>
		std::optional<Answer> request(Mask mask, WorkerPool &pool, std::shared_ptr<void> lifetime, F compute)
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
			auto reservation = std::make_shared<Reservation>(*this, mask, std::move(lifetime));
			auto answer = reservation->task.answer();
			_pending.emplace(mask, answer);
			reservation->registered = true;
			lock.unlock();
			try
			{
				(void)pool.submit(_run(reservation, std::optional<F>{std::move(compute)}));
			} catch (...)
			{
				reservation->settle(std::current_exception());
			}
			return answer;
		}
	};
}
