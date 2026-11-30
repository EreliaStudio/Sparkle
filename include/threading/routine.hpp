#pragma once

#include <coroutine>
#include <functional>
#include <optional>
#include <utility>

#include "threading/task.hpp"

namespace spk
{
	class WorkerPool;

	template <typename T>
	struct RoutineResult
	{
		std::optional<T> result;

		void return_value(T value)
		{
			result.emplace(std::move(value));
		}
	};

	template <>
	struct RoutineResult<void>
	{
		void return_void() noexcept
		{
		}
	};

	// Lazy, move-only coroutine. A WorkerPool owns execution after submission.
	template <typename T>
	class Routine
	{
		template <typename TAnswer>
		class Awaiter
		{
			TAnswer _answer;
			std::function<void()> _wake;
			typename TAnswer::CompletionContract _contract;

		public:
			Awaiter(TAnswer answer, std::function<void()> wake) :
				_answer(std::move(answer)),
				_wake(std::move(wake))
			{
			}

			bool await_ready() const noexcept
			{
				using Status = decltype(_answer.status());
				return _answer.status() != Status::Pending;
			}

			void await_suspend(std::coroutine_handle<>)
			{
				_contract = _answer.subscribeToCompletion(_wake);
			}

			decltype(auto) await_resume()
			{
				_contract.resign();
				return _answer.get();
			}
		};

	public:
		struct promise_type : RoutineResult<T>
		{
			std::function<void()> wake;
			std::exception_ptr failure;

			Routine get_return_object()
			{
				return Routine(std::coroutine_handle<promise_type>::from_promise(*this));
			}

			std::suspend_always initial_suspend() noexcept
			{
				return {};
			}

			std::suspend_always final_suspend() noexcept
			{
				return {};
			}

			void unhandled_exception() noexcept
			{
				failure = std::current_exception();
			}

			template <typename TAnswer>
			auto await_transform(TAnswer answer)
			{
				return Awaiter<TAnswer>(std::move(answer), wake);
			}
		};

	private:
		friend class WorkerPool;
		using Handle = std::coroutine_handle<promise_type>;
		Handle _handle;

		explicit Routine(Handle handle) noexcept :
			_handle(handle)
		{
		}

		void _reset() noexcept
		{
			if (_handle)
			{
				std::exchange(_handle, {}).destroy();
			}
		}

	public:
		Routine(const Routine &) = delete;
		Routine &operator=(const Routine &) = delete;

		Routine(Routine &&other) noexcept :
			_handle(std::exchange(other._handle, {}))
		{
		}

		Routine &operator=(Routine &&other) noexcept
		{
			if (this != &other)
			{
				_reset();
				_handle = std::exchange(other._handle, {});
			}
			return *this;
		}

		~Routine()
		{
			_reset();
		}
	};
}
