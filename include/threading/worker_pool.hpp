#pragma once

#include <concepts>
#include <condition_variable>
#include <cstdint>
#include <list>
#include <mutex>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <stop_token>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <exception.hpp>

#include <threading/routine.hpp>
#include <threading/task.hpp>

namespace spk
{
	class WorkerPool final
	{
	public:
		class Job
		{
		private:
			virtual void _execute() noexcept = 0;
			virtual bool _resume(std::function<void()>)
			{
				_execute();
				return true;
			}
			virtual bool _isRoutine() const noexcept
			{
				return false;
			}
			virtual void _cancel(std::exception_ptr) noexcept
			{
			}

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
		template <typename TResult>
			requires(std::movable<TResult> || std::is_void_v<TResult>)
		class TaskJob final : public Job, private Task<TResult>
		{
		private:
			std::move_only_function<TResult()> _operation;

			void _execute() noexcept override
			{
				try
				{
					if constexpr (std::is_void_v<TResult>)
					{
						_operation();
						this->validate();
					}
					else
					{
						this->validate(_operation());
					}
				} catch (...)
				{
					try
					{
						this->fail(std::current_exception());
					} catch (...)
					{
						std::terminate();
					}
				}
			}

		public:
			template <typename TOperation>
				requires std::invocable<std::decay_t<TOperation> &> &&
						 std::convertible_to<
							 std::invoke_result_t<std::decay_t<TOperation> &>,
							 TResult>
			explicit TaskJob(TOperation &&operation) :
				_operation(std::forward<TOperation>(operation))
			{
			}

			template <typename TOperation>
				requires std::invocable<std::decay_t<TOperation> &> &&
							 std::convertible_to<
								 std::invoke_result_t<std::decay_t<TOperation> &>,
								 TResult>
			TaskJob(
				Task<TResult> &&task,
				TOperation &&operation) :
				Task<TResult>(std::move(task)),
				_operation(std::forward<TOperation>(operation))
			{
			}

			[[nodiscard]] typename Task<TResult>::Answer answer() const
			{
				return Task<TResult>::answer();
			}
		};

		template <typename TOperation>
		using OperationResult = std::remove_cvref_t<
			std::invoke_result_t<
				std::decay_t<TOperation> &>>;

		template <typename T>
		class RoutineJob final : public Job
		{
			Routine<T> _routine;
			Task<T> _task;

			void _execute() noexcept override
			{
				std::terminate();
			}

			bool _isRoutine() const noexcept override
			{
				return true;
			}

			bool _resume(std::function<void()> wake) override
			{
				auto handle = _routine._handle;
				handle.promise().wake = std::move(wake);
				handle.resume();
				if (!handle.done())
				{
					return false;
				}
				try
				{
					if (handle.promise().failure)
					{
						std::rethrow_exception(handle.promise().failure);
					}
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
			explicit RoutineJob(Routine<T> routine) :
				_routine(std::move(routine))
			{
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
						done = job->_resume(job->_isRoutine() ? callback(job) : std::function<void()>{});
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
						scheduler->run(stopToken);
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

		template <typename T>
		[[nodiscard]] typename Task<T>::Answer submit(Routine<T> routine)
		{
			if (!routine._handle)
			{
				throw Exception("Cannot submit an empty routine");
			}
			auto job = std::make_shared<RoutineJob<T>>(std::move(routine));
			auto answer = job->answer();
			_scheduler->publish(std::move(job));
			return answer;
		}

		template <typename TResult, typename TOperation>
			requires(std::movable<TResult> || std::is_void_v<TResult>) &&
					std::invocable<std::decay_t<TOperation> &> &&
					std::convertible_to<
						std::invoke_result_t<std::decay_t<TOperation> &>,
						TResult>
		[[nodiscard]] typename Task<TResult>::Answer submit(
			Task<TResult> &&task,
			TOperation &&operation)
		{
			auto job =
				std::make_shared<TaskJob<TResult>>(
					std::move(task),
					std::forward<TOperation>(operation));
			auto answer = job->answer();

			_scheduler->publish(std::move(job));

			return answer;
		}

		template <typename TOperation>
			requires std::invocable<std::decay_t<TOperation> &> &&
					 (std::movable<OperationResult<TOperation>> || std::is_void_v<OperationResult<TOperation>>)
		[[nodiscard]] auto submit(TOperation &&operation)
		{
			using TResult =
				OperationResult<TOperation>;

			auto task =
				std::make_shared<TaskJob<TResult>>(
					std::forward<TOperation>(operation));
			auto answer = task->answer();

			_scheduler->publish(std::move(task));

			return answer;
		}

		[[nodiscard]] std::size_t workerCount() const noexcept
		{
			return _workers.size();
		}
	};
}
