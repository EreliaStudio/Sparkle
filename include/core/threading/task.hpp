#pragma once

#include <atomic>
#include <concepts>
#include <coroutine>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include <core/base/exception.hpp>
#include <core/base/contract_provider.hpp>

namespace spk
{
	class WorkerPool;

	// Pending answers must be awaited, not blocked on, inside a worker.
	class TaskWaitContext
	{
		friend class WorkerPool;
		inline static thread_local const void *_scheduler = nullptr;

	public:
		static void ensureBlockingAllowed()
		{
			if (_scheduler != nullptr)
			{
				throw Exception("A worker must co_await a pending task answer");
			}
		}
	};

	template <typename TResult>
	class Task;

	template <typename TResult>
	class Task
	{
		static_assert(std::movable<TResult>);

	public:
		class Routine;

		enum class Status
		{
			Pending,
			Completed,
			Failed
		};

	private:
		using CompletionProvider = ContractProvider<>;

		struct State
		{
			std::atomic<Status> status = Status::Pending;
			std::optional<TResult> result;
			std::exception_ptr failure;
			std::mutex completionMutex;
			CompletionProvider completionProvider;
		};

	public:
		class Answer final
		{
		public:
			using CompletionCallback =
				typename CompletionProvider::callback_type;
			using CompletionContract =
				typename CompletionProvider::Contract;

		private:
			std::shared_ptr<State> _state;

			explicit Answer(std::shared_ptr<State> state) :
				_state(std::move(state))
			{
			}

			friend class Task;

		public:
			[[nodiscard]] Status status() const noexcept
			{
				return _state->status.load(
					std::memory_order_acquire);
			}

			void wait() const
			{
				Status current = status();
				while (current == Status::Pending)
				{
					TaskWaitContext::ensureBlockingAllowed();
					_state->status.wait(
						Status::Pending,
						std::memory_order_acquire);
					current = status();
				}
			}

			[[nodiscard]] const TResult &get() const
			{
				wait();
				if (status() == Status::Failed)
				{
					std::rethrow_exception(
						_state->failure);
				}
				return *_state->result;
			}

			[[nodiscard]] const TResult &result() const
			{
				if (status() != Status::Completed)
				{
					throw spk::Exception(
						"Task result is not available");
				}
				return *_state->result;
			}

			[[nodiscard]] std::exception_ptr failure() const
			{
				if (status() != Status::Failed)
				{
					throw spk::Exception(
						"Task failure is not available");
				}
				return _state->failure;
			}

			[[nodiscard]] CompletionContract subscribeToCompletion(
				CompletionCallback callback) const
			{
				{
					const std::scoped_lock lock(
						_state->completionMutex);

					if (
						_state->status.load(
							std::memory_order_acquire) ==
						Status::Pending)
					{
						return _state->completionProvider.subscribe(
							[callback = std::move(callback)]() mutable {
								try
								{
									callback();
								} catch (...)
								{
								}
							});
					}
				}

				try
				{
					callback();
				} catch (...)
				{
				}

				return CompletionContract();
			}
		};

	private:
		std::shared_ptr<State> _state =
			std::make_shared<State>();

		void _notifyCompletion() noexcept
		{
			_state->status.notify_all();
			try
			{
				_state->completionProvider.trigger();
			} catch (...)
			{
			}
			_state->completionProvider.invalidate();
		}

		void _ensurePendingLocked() const
		{
			if (
				_state->status.load(
					std::memory_order_relaxed) !=
				Status::Pending)
			{
				throw spk::Exception(
					"Task is already settled");
			}
		}

	public:
		Task() = default;
		Task(const Task &) = delete;
		Task(Task &&) noexcept = default;

		Task &operator=(const Task &) = delete;
		Task &operator=(Task &&) noexcept = default;

		[[nodiscard]] Answer answer() const
		{
			return Answer(_state);
		}

		void validate(TResult result)
		{
			{
				const std::scoped_lock lock(
					_state->completionMutex);
				_ensurePendingLocked();
				_state->result.emplace(
					std::move(result));
				_state->status.store(
					Status::Completed,
					std::memory_order_release);
			}

			_notifyCompletion();
		}

		void fail(std::exception_ptr failure)
		{
			if (failure == nullptr)
			{
				throw spk::Exception(
					"Task failure cannot be null");
			}

			{
				const std::scoped_lock lock(
					_state->completionMutex);
				_ensurePendingLocked();
				_state->failure = std::move(failure);
				_state->status.store(
					Status::Failed,
					std::memory_order_release);
			}

			_notifyCompletion();
		}
	};
	template <>
	class Task<void>
	{
	public:
		class Routine;

		enum class Status
		{
			Pending,
			Completed,
			Failed
		};

	private:
		using CompletionProvider = ContractProvider<>;

		struct State
		{
			std::atomic<Status> status = Status::Pending;
			std::exception_ptr failure;
			std::mutex completionMutex;
			CompletionProvider completionProvider;
		};

	public:
		class Answer final
		{
		public:
			using CompletionCallback = typename CompletionProvider::callback_type;
			using CompletionContract = typename CompletionProvider::Contract;

		private:
			std::shared_ptr<State> _state;

			explicit Answer(std::shared_ptr<State> state) :
				_state(std::move(state))
			{
			}

			friend class Task;

		public:
			[[nodiscard]] Status status() const noexcept
			{
				return _state->status.load(std::memory_order_acquire);
			}

			void wait() const
			{
				Status current = status();
				while (current == Status::Pending)
				{
					TaskWaitContext::ensureBlockingAllowed();
					_state->status.wait(Status::Pending, std::memory_order_acquire);
					current = status();
				}
			}

			void get() const
			{
				wait();
				if (status() == Status::Failed)
				{
					std::rethrow_exception(_state->failure);
				}
			}

			[[nodiscard]] std::exception_ptr failure() const
			{
				if (status() != Status::Failed)
				{
					throw spk::Exception("Task failure is not available");
				}
				return _state->failure;
			}

			[[nodiscard]] CompletionContract subscribeToCompletion(CompletionCallback callback) const
			{
				{
					const std::scoped_lock lock(_state->completionMutex);
					if (_state->status.load(std::memory_order_acquire) == Status::Pending)
					{
						return _state->completionProvider.subscribe(
							[callback = std::move(callback)]() mutable {
								try
								{
									callback();
								} catch (...)
								{
								}
							});
					}
				}

				try
				{
					callback();
				} catch (...)
				{
				}
				return CompletionContract();
			}
		};

	private:
		std::shared_ptr<State> _state = std::make_shared<State>();

		void _notifyCompletion() noexcept
		{
			_state->status.notify_all();
			try
			{
				_state->completionProvider.trigger();
			} catch (...)
			{
			}
			_state->completionProvider.invalidate();
		}

		void _ensurePendingLocked() const
		{
			if (_state->status.load(std::memory_order_relaxed) != Status::Pending)
			{
				throw spk::Exception("Task is already settled");
			}
		}

	public:
		Task() = default;
		Task(const Task &) = delete;
		Task(Task &&) noexcept = default;
		Task &operator=(const Task &) = delete;
		Task &operator=(Task &&) noexcept = default;

		[[nodiscard]] Answer answer() const
		{
			return Answer(_state);
		}

		void validate()
		{
			{
				const std::scoped_lock lock(_state->completionMutex);
				_ensurePendingLocked();
				_state->status.store(Status::Completed, std::memory_order_release);
			}
			_notifyCompletion();
		}

		void fail(std::exception_ptr failure)
		{
			if (failure == nullptr)
			{
				throw spk::Exception("Task failure cannot be null");
			}
			{
				const std::scoped_lock lock(_state->completionMutex);
				_ensurePendingLocked();
				_state->failure = std::move(failure);
				_state->status.store(Status::Failed, std::memory_order_release);
			}
			_notifyCompletion();
		}
	};

	// Shared coroutine implementation for Task<T> and Task<void>.
	class TaskRoutineSupport
	{
		template <typename>
		friend class Task;
		friend class WorkerPool;

		struct Marker
		{
		};

		struct Control
		{
			std::coroutine_handle<> active;
			std::function<void()> wake;
			bool continueImmediately = false;
		};

		template <typename R>
		struct Forward
		{
			R routine;
		};

		struct SetFailure
		{
			std::exception_ptr cause;
		};

		struct Failure
		{
			std::exception_ptr cause;

			explicit Failure(const std::exception_ptr &error) noexcept :
				cause(error)
			{
			}
		};

		template <typename T, bool = std::is_void_v<T>>
		struct RoutineResult
		{
			std::exception_ptr failure;
			std::optional<T> result;

			void return_value(T value)
			{
				result.emplace(std::move(value));
			}

			// Publish an already captured failure without unwinding the coroutine.
			void return_value(const Failure &value)
			{
				if (!value.cause)
				{
					throw Exception("Routine failure cannot be null");
				}
				failure = value.cause;
			}
		};

		template <typename T>
		struct RoutineResult<T, true>
		{
			std::exception_ptr failure;

			void return_void() noexcept
			{
			}
		};

		// Lazy, move-only coroutine. A WorkerPool owns execution after submission.
		template <typename T, typename TDerived>
		class Implementation : public Marker
		{
			template <typename TAnswer, bool TOwnResult>
			class Awaiter
			{
				TAnswer _answer;
				Control &_control;
				typename TAnswer::CompletionContract _contract;

			public:
				Awaiter(TAnswer answer, Control &control) :
					_answer(std::move(answer)),
					_control(control)
				{
				}

				bool await_ready() const noexcept
				{
					using Status = decltype(_answer.status());
					return _answer.status() != Status::Pending;
				}

				void await_suspend(std::coroutine_handle<>)
				{
					_contract = _answer.subscribeToCompletion(_control.wake);
				}

				decltype(auto) await_resume()
				{
					_contract.resign();
					using Result = decltype(_answer.get());
					if constexpr (!TOwnResult || std::is_void_v<Result>)
					{
						return _answer.get();
					}
					else if constexpr (requires { _answer.answers(); })
					{
						const auto answers = _answer.get();
						return std::vector<typename decltype(answers)::value_type>(answers.begin(), answers.end());
					}
					else
					{
						using Value = std::remove_cvref_t<Result>;
						static_assert(std::copy_constructible<Value>, "Keep a named Answer alive when awaiting a move-only result");
						return Value(_answer.get());
					}
				}
			};

			template <typename R, bool TForward = false>
			class ChildAwaiter
			{
				R _child;
				Control &_control;

			public:
				ChildAwaiter(R child, Control &control) :
					_child(std::move(child)),
					_control(control)
				{
				}

				bool await_ready() const noexcept
				{
					return false;
				}

				void await_suspend(std::coroutine_handle<> parent)
				{
					if (!_child._handle)
					{
						throw Exception("Cannot await an empty routine");
					}
					auto &promise = _child._handle.promise();
					promise.control = &_control;
					promise.continuation = parent;
					_control.active = _child._handle;
					_control.continueImmediately = true;
				}

				auto await_resume()
				{
					auto &promise = _child._handle.promise();
					if constexpr (TForward)
					{
						return std::move(static_cast<RoutineResult<typename R::Result> &>(promise));
					}
					else
					{
						if (promise.failure)
						{
							std::rethrow_exception(promise.failure);
						}
						if constexpr (!std::is_void_v<typename R::Result>)
						{
							return std::move(*promise.result);
						}
					}
				}
			};

		public:
			using Result = T;
			using Failure = TaskRoutineSupport::Failure;

			struct promise_type : RoutineResult<T>
			{
				using RoutineResult<T>::failure;
				Control *control = nullptr;
				std::coroutine_handle<> continuation;

				struct FinalAwaiter
				{
					bool await_ready() const noexcept
					{
						return false;
					}

					void await_suspend(std::coroutine_handle<promise_type> handle) const noexcept
					{
						auto &promise = handle.promise();
						if (promise.continuation)
						{
							promise.control->active = promise.continuation;
							promise.control->continueImmediately = true;
						}
					}

					void await_resume() const noexcept
					{
					}
				};

				TDerived get_return_object()
				{
					return TDerived(std::coroutine_handle<promise_type>::from_promise(*this));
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

				// The callable adapter forwards the child outcome without rethrowing.
				template <typename R>
				auto await_transform(Forward<R> child)
				{
					return ChildAwaiter<R, true>(std::move(child.routine), *control);
				}

				std::suspend_never await_transform(SetFailure error) noexcept
				{
					failure = std::move(error.cause);
					return {};
				}

				template <typename R>
					requires std::derived_from<R, Marker>
				auto await_transform(R child)
				{
					return ChildAwaiter<R>(std::move(child), *control);
				}

				template <typename TAnswer>
					requires(!std::derived_from<std::remove_cvref_t<TAnswer>, Marker>) && requires(const std::remove_reference_t<TAnswer> &answer) { answer.status(); answer.get(); }
				auto await_transform(TAnswer &&answer)
				{
					return Awaiter<std::remove_cvref_t<TAnswer>, !std::is_lvalue_reference_v<TAnswer>>(std::forward<TAnswer>(answer), *control);
				}
			};

		private:
			friend class WorkerPool;
			template <typename, typename>
			friend class Implementation;
			using Handle = std::coroutine_handle<promise_type>;
			Handle _handle;

			explicit Implementation(Handle handle) noexcept :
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
			Implementation(const Implementation &) = delete;
			Implementation &operator=(const Implementation &) = delete;

			Implementation(Implementation &&other) noexcept :
				_handle(std::exchange(other._handle, {}))
			{
			}

			Implementation &operator=(Implementation &&other) noexcept
			{
				if (this != &other)
				{
					_reset();
					_handle = std::exchange(other._handle, {});
				}
				return *this;
			}

			~Implementation()
			{
				_reset();
			}
		};
	};

	template <typename T>
	class Task<T>::Routine final : public TaskRoutineSupport::Implementation<T, typename Task<T>::Routine>
	{
		using Base = TaskRoutineSupport::Implementation<T, typename Task<T>::Routine>;
		using Base::Base;
	};

	class Task<void>::Routine final : public TaskRoutineSupport::Implementation<void, Task<void>::Routine>
	{
		using Base = TaskRoutineSupport::Implementation<void, Task<void>::Routine>;
		using Base::Base;
	};

}
