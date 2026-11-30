#pragma once

#include <concepts>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <diagnostics/profiler.hpp>
#include <exception.hpp>

#include <threading/task.hpp>

namespace spk
{
	class WorkerPool final
	{
	public:
		class Job
		{
		private:
			virtual bool _resume(std::function<void()> wake) = 0;
			virtual void _cancel(std::exception_ptr error) noexcept = 0;

			enum class Phase
			{
				Ready,
				Running,
				Suspended,
				Done
			};

			Phase phase = Phase::Ready;
			bool notified = false;
			std::uint64_t epoch = 0;
			std::list<std::shared_ptr<Job>>::iterator position;

			friend class WorkerPool;

		public:
			virtual ~Job() = default;
		};

	private:
		template <typename T>
		struct OperationTraits
		{
			using Result = T;
			static constexpr bool routine = false;
		};

		template <typename R>
			requires std::derived_from<R, TaskRoutineSupport::Marker>
		struct OperationTraits<R>
		{
			using Result = typename R::Result;
			static constexpr bool routine = true;
		};

		template <typename F>
		using Operation = OperationTraits<std::remove_cvref_t<std::invoke_result_t<std::decay_t<F> &>>>;

		template <typename T, typename F>
		static typename Task<T>::Routine _adapt(F operation)
		{
			if constexpr (Operation<F>::routine)
			{
				auto outcome = co_await TaskRoutineSupport::Forward{std::invoke(operation)};
				if constexpr (std::is_void_v<T>)
				{
					if (outcome.failure)
					{
						co_await TaskRoutineSupport::SetFailure{outcome.failure};
					}
					co_return;
				}
				else
				{
					if (outcome.failure)
					{
						const typename Task<T>::Routine::Failure failure(outcome.failure);
						co_return failure;
					}
					co_return std::move(*outcome.result);
				}
			}
			else if constexpr (std::is_void_v<T>)
			{
				std::invoke(operation);
				co_return;
			}
			else
			{
				co_return std::invoke(operation);
			}
		}

		template <typename T>
		class RoutineJob final : public Job
		{
			TaskRoutineSupport::Control _control;
			Profiler::RoutineTimeMeasurement::Execution _measurementExecution;
			typename Task<T>::Routine _routine;
			Task<T> _task;

			bool _resume(std::function<void()> wake) override
			{
				auto handle = _routine._handle;
				_control.wake = std::move(wake);
				// Return to an ordinary stack frame between nested coroutine resumes.
				// This avoids recursive resume chains and ABI-specific symmetric transfer.
				{
					const Profiler::RoutineTimeMeasurement::Execution::Activation activation(_measurementExecution);
					do
					{
						_control.continueImmediately = false;
						_control.active.resume();
					} while (_control.continueImmediately);
				}
				if (!handle.done())
				{
					return false;
				}
				if (handle.promise().failure)
				{
					_cancel(handle.promise().failure);
					return true;
				}
				try
				{
					if constexpr (std::is_void_v<T>)
					{
						_routine._reset();
						_task.validate();
					}
					else
					{
						T result = std::move(*handle.promise().result);
						_routine._reset();
						_task.validate(std::move(result));
					}
				} catch (...)
				{
					_cancel(std::current_exception());
				}
				return true;
			}

			void _cancel(std::exception_ptr error) noexcept override
			{
				_routine._reset();
				_task.fail(std::move(error));
			}

		public:
			RoutineJob(Task<T> task, typename Task<T>::Routine routine) :
				_routine(std::move(routine)),
				_task(std::move(task))
			{
				_control.active = _routine._handle;
				_routine._handle.promise().control = &_control;
			}

			auto answer() const
			{
				return _task.answer();
			}
		};

		struct Scheduler : std::enable_shared_from_this<Scheduler>
		{
			using JobContainer = std::list<std::shared_ptr<Job>>;
			std::mutex mutex;
			std::condition_variable_any condition;
			JobContainer ready, running, suspended;
			bool closed = false;

			void publish(std::shared_ptr<Job> job)
			{
				{
					const std::scoped_lock lock(mutex);
					if (closed)
					{
						throw Exception("WorkerPool is closed");
					}
					ready.push_back(job);
					job->position = std::prev(ready.end());
				}
				condition.notify_one();
			}

			void wake(const std::shared_ptr<Job> &job, std::uint64_t epoch) noexcept
			{
				{
					const std::scoped_lock lock(mutex);
					if (closed || job->epoch != epoch)
					{
						return;
					}
					if (job->phase == Job::Phase::Running)
					{
						job->notified = true;
					}
					else if (job->phase == Job::Phase::Suspended)
					{
						ready.splice(ready.end(), suspended, job->position);
						job->phase = Job::Phase::Ready;
					}
				}
				condition.notify_one();
			}

			std::shared_ptr<Job> take(std::stop_token stop)
			{
				std::unique_lock lock(mutex);
				if (!condition.wait(lock, stop, [&] {
						return !ready.empty();
					}))
				{
					return {};
				}
				auto job = ready.front();
				running.splice(running.end(), ready, job->position);
				job->phase = Job::Phase::Running;
				job->notified = false;
				++job->epoch;
				return job;
			}

			void finish(const std::shared_ptr<Job> &job, bool done)
			{
				{
					const std::scoped_lock lock(mutex);
					if (done)
					{
						job->phase = Job::Phase::Done;
						running.erase(job->position);
					}
					else if (job->notified)
					{
						job->phase = Job::Phase::Ready;
						ready.splice(ready.end(), running, job->position);
					}
					else
					{
						job->phase = Job::Phase::Suspended;
						suspended.splice(suspended.end(), running, job->position);
					}
				}
				condition.notify_one();
			}

			std::function<void()> callback(const std::shared_ptr<Job> &job)
			{
				return [scheduler = weak_from_this(), weak = std::weak_ptr<Job>(job), epoch = job->epoch] {
					if (auto owner = scheduler.lock())
					{
						if (auto current = weak.lock())
						{
							owner->wake(current, epoch);
						}
					}
				};
			}

			void run(std::stop_token stop)
			{
				while (auto job = take(stop))
				{
					bool done = true;
					try
					{
						done = job->_resume(callback(job));
					} catch (...)
					{
						job->_cancel(std::current_exception());
					}
					finish(job, done);
				}
			}

			void close()
			{
				JobContainer abandoned;
				{
					const std::scoped_lock lock(mutex);
					closed = true;
					abandoned.splice(abandoned.end(), suspended);
					abandoned.splice(abandoned.end(), ready);
				}
				const auto error = std::make_exception_ptr(Exception("WorkerPool stopped before routine completion"));
				for (const auto &job : abandoned)
				{
					job->_cancel(error);
				}
			}
		};

		std::shared_ptr<Scheduler> _scheduler = std::make_shared<Scheduler>();
		std::vector<std::jthread> _workers;

		[[nodiscard]] static std::size_t _defaultWorkerCount() noexcept
		{
			const auto count = std::thread::hardware_concurrency();
			return count == 0u ? 1u : static_cast<std::size_t>(count);
		}

	public:
		WorkerPool() :
			WorkerPool(_defaultWorkerCount())
		{
		}

		explicit WorkerPool(std::size_t workerCount)
		{
			if (workerCount == 0u)
			{
				throw spk::Exception(
					"WorkerPool requires at least one worker");
			}

			_workers.reserve(workerCount);
			for (std::size_t index = 0; index < workerCount; ++index)
			{
				_workers.emplace_back(
					[scheduler = _scheduler](std::stop_token stopToken) {
						TaskWaitContext::_scheduler = scheduler.get();
						scheduler->run(stopToken);
						TaskWaitContext::_scheduler = nullptr;
					});
			}
		}

		WorkerPool(const WorkerPool &) = delete;
		WorkerPool(WorkerPool &&) = delete;

		WorkerPool &operator=(const WorkerPool &) = delete;
		WorkerPool &operator=(WorkerPool &&) = delete;

		~WorkerPool()
		{
			for (auto &worker : _workers)
			{
				worker.request_stop();
			}
			_workers.clear();
			_scheduler->close();
		}

		template <typename R>
			requires std::derived_from<R, TaskRoutineSupport::Marker>
		[[nodiscard]] auto submit(R routine)
		{
			using T = typename R::Result;
			if (!routine._handle)
			{
				throw Exception("Cannot submit an empty routine");
			}
			return submit(Task<T>{}, std::move(routine));
		}

		template <typename T>
		[[nodiscard]] typename Task<T>::Answer submit(Task<T> task, typename Task<T>::Routine routine)
		{
			if (!routine._handle)
			{
				throw Exception("Cannot submit an empty routine");
			}
			auto job = std::make_shared<RoutineJob<T>>(std::move(task), std::move(routine));
			auto answer = job->answer();
			_scheduler->publish(std::move(job));
			return answer;
		}

		template <typename T, typename F>
			requires std::invocable<std::decay_t<F> &> && std::convertible_to<typename Operation<F>::Result, T>
		[[nodiscard]] typename Task<T>::Answer submit(Task<T> &&task, F &&operation)
		{
			return submit(std::move(task), _adapt<T>(std::forward<F>(operation)));
		}

		template <typename F>
			requires std::invocable<std::decay_t<F> &>
		[[nodiscard]] auto submit(F &&operation)
		{
			using T = typename Operation<F>::Result;
			return submit(_adapt<T>(std::forward<F>(operation)));
		}

		[[nodiscard]] bool isWorkerThread() const noexcept
		{
			return TaskWaitContext::_scheduler == _scheduler.get();
		}

		[[nodiscard]] std::size_t workerCount() const noexcept
		{
			return _workers.size();
		}
	};
}
