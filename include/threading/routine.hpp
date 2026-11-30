#pragma once

#include <coroutine>
#include <type_traits>
#include <functional>
#include <optional>
#include <utility>

#include "threading/task.hpp"

namespace spk
{
	class WorkerPool;

	struct RoutineControl
	{
		std::coroutine_handle<> active;
		std::function<void()> wake;
	};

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

			template <typename U>
		class ChildAwaiter
		{
			Routine<U> _child;
			RoutineControl &_control;

		public:
			ChildAwaiter(Routine<U> child, RoutineControl &control) :
				_child(std::move(child)),
				_control(control)
			{
			}

			bool await_ready() const noexcept
			{
				return false;
			}

			std::coroutine_handle<> await_suspend(std::coroutine_handle<> parent)
			{
				if (!_child._handle)
				{
					throw Exception("Cannot await an empty routine");
				}
				auto &promise = _child._handle.promise();
				promise.control = &_control;
				promise.continuation = parent;
				_control.active = _child._handle;
				return _child._handle;
			}

			U await_resume()
			{
				auto &promise = _child._handle.promise();
				if (promise.failure)
				{
					std::rethrow_exception(promise.failure);
				}
				if constexpr (!std::is_void_v<U>)
				{
					return std::move(*promise.result);
				}
			}
		};

	public:
		using Result = T;

		struct promise_type : RoutineResult<T>
		{
			RoutineControl *control = nullptr;
			std::coroutine_handle<> continuation;
			std::exception_ptr failure;

			struct FinalAwaiter
			{
				bool await_ready() const noexcept
				{
					return false;
				}

				std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> handle) const noexcept
				{
					auto &promise = handle.promise();
					if (promise.continuation)
					{
						promise.control->active = promise.continuation;
						return promise.continuation;
					}
					return std::noop_coroutine();
				}

				void await_resume() const noexcept
				{
				}
			};

			Routine get_return_object()
			{
				return Routine(std::coroutine_handle<promise_type>::from_promise(*this));
			}

			std::suspend_always initial_suspend() noexcept
			{
				return {};
			}

			FinalAwaiter final_suspend() noexcept
			{
				return {};
			}

			void unhandled_exception() noexcept
			{
				failure = std::current_exception();
			}

			template <typename U>
			auto await_transform(Routine<U> child)
			{
				return ChildAwaiter<U>(std::move(child), *control);
			}

			template <typename TAnswer>
			auto await_transform(TAnswer answer)
			{
				return Awaiter<TAnswer>(std::move(answer), control->wake);
			}
		};

	private:
		friend class WorkerPool;
		template <typename>
		friend class Routine;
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
