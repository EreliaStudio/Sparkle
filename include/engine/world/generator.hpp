#pragma once
#include "core/runtime/profiler.hpp"
#include "engine/ecs/services.hpp"
#include "engine/voxel/chunk_coordinate.hpp"
#include "engine/world/generation_state.hpp"
#include "core/threading/task_group.hpp"
#include "core/threading/worker_pool.hpp"
#include <span>

namespace spk::World
{
	template <typename T>
	concept GenerationData = requires(T &data) { { data.flush() } -> std::same_as<void>; };

	template <typename TChunk, GenerationData TGenerationData>
	class Generator
	{
	public:
		using Mask = GenerationState::Mask;
		inline static constexpr const char *GenerationMeasurement = "Generation/chunk";
		class Context;
		class Pass
		{
		public:
			using Context = Generator::Context;
			using Mask = Generator::Mask;
			virtual ~Pass() = default;
			virtual Mask mask() const = 0;
			virtual Mask dependencyMask() const
			{
				return 0;
			}
			virtual Task<void>::Routine apply(const ChunkCoordinate &coordinate, Context &context) = 0;
		};
		class ColumnPass : public Pass
		{
		protected:
			virtual Task<void>::Routine _applyColumn(const Vector2Int &coordinate, Context &context) = 0;

		public:
			Task<void>::Routine apply(const ChunkCoordinate &coordinate, Context &context) final
			{
				const Vector2Int column{coordinate.x, coordinate.z};
				co_await _applyColumn(column, context);
			}
		};

	private:
		struct Producer
		{
			std::unique_ptr<Pass> pass;
			Mask output, dependencies;
			bool column;
		};
		struct Execution
		{
			Generator &owner;
			ChunkCoordinate coordinate;
			GenerationState chunk;
			bool prepared = false;

			Execution(Generator &generator, ChunkCoordinate value) :
				owner(generator),
				coordinate(value)
			{
				const std::scoped_lock lock(owner._admission);
				++owner._active;
				owner._generated = true;
			}

			~Execution()
			{
				if (prepared)
				{
					owner._cleanGenerationData(coordinate, owner._generationData);
				}
				const std::scoped_lock lock(owner._admission);
				--owner._active;
			}
		};

		// Joining dependencies only requires their terminal status. Preserve the
		// original exception_ptr rather than repeatedly throwing and recapturing it
		// in coroutine loops (notably LLVM issue #182584 on the Windows ABI).
		class Completion
		{
			GenerationState::Answer _answer;

		public:
			using CompletionContract = GenerationState::Answer::CompletionContract;
			using CompletionCallback = GenerationState::Answer::CompletionCallback;

			explicit Completion(GenerationState::Answer answer) :
				_answer(std::move(answer))
			{
			}

			auto status() const noexcept
			{
				return _answer.status();
			}

			auto subscribeToCompletion(CompletionCallback callback) const
			{
				return _answer.subscribeToCompletion(std::move(callback));
			}

			std::exception_ptr get() const
			{
				return _answer.status() == Task<void>::Status::Failed ? _answer.failure() : std::exception_ptr{};
			}
		};

		static std::exception_ptr _generationFailure(const std::exception_ptr &failure)
		{
			try
			{
				std::rethrow_exception(failure);
			} catch (const Exception &)
			{
				return failure;
			} catch (...)
			{
				return std::make_exception_ptr(Exception("Chunk generation failed", failure));
			}
		}

	public:
		class Context
		{
			friend class Generator;
			Generator &_generator;
			std::shared_ptr<Execution> _execution;
			WorkerPool &_pool;
			Mask _dependencies;
			std::vector<GenerationState::Answer> _answers;
			Context(Generator &generator, std::shared_ptr<Execution> execution, WorkerPool &pool, Mask dependencies) :
				_generator(generator),
				_execution(std::move(execution)),
				_pool(pool),
				_dependencies(dependencies)
			{
			}
			Task<std::exception_ptr>::Routine _finish()
			{
				std::exception_ptr failure;
				for (const auto &answer : _answers)
				{
					const Completion completion(answer);
					auto childFailure = co_await completion;
					if (!failure)
					{
						failure = std::move(childFailure);
					}
				}
				co_return failure;
			}
			template <typename Coordinate>
			auto _request(std::span<const Coordinate> coordinates, Mask mask)
			{
				if ((mask & ~_dependencies) != 0)
				{
					throw Exception("Requested undeclared generation dependency");
				}
				TaskGroup<void> group;
				const auto passCount = _generator._passes.size();
				if (passCount != 0 && coordinates.size() > (_answers.max_size() - _answers.size()) / passCount)
				{
					throw Exception("Too many generation dependencies");
				}
				_answers.reserve(_answers.size() + coordinates.size() * passCount);
				for (const auto &coordinate : coordinates)
				{
					for (const auto &producer : _generator._passes)
					{
						if (!(producer.output & mask))
						{
							continue;
						}
						ChunkCoordinate target;
						if constexpr (std::same_as<Coordinate, Vector2Int>)
						{
							if (!producer.column)
							{
								throw Exception("A column coordinate cannot request chunk data");
							}
							target = {coordinate.x, 0, coordinate.y};
						}
						else
						{
							target = coordinate;
						}
						if (!producer.column && target != _execution->coordinate)
						{
							throw Exception("Chunk scratch is available only for the requested chunk");
						}
						auto answer = _generator._request(producer, target, _execution, _pool);
						if (!answer)
						{
							continue;
						}
						_answers.push_back(*answer);
						group.add(*answer);
					}
				}
				return std::move(group).answer();
			}

		public:
			Context(const Context &) = delete;
			~Context() = default;
			TGenerationData &data() const noexcept
			{
				return _generator._generationData;
			}
			Generator &generator() const noexcept
			{
				return _generator;
			}
			// The pass collection is immutable while a generation is active.
			template <typename TPass>
			[[nodiscard]] TPass *findPass(Mask mask) const noexcept
			{
				for (const auto &producer : _generator._passes)
				{
					if (producer.output == mask)
					{
						return dynamic_cast<TPass *>(producer.pass.get());
					}
				}
				return nullptr;
			}

			auto request(std::span<const Vector2Int> coordinates, Mask mask)
			{
				return _request(coordinates, mask);
			}
			auto request(std::span<const ChunkCoordinate> coordinates, Mask mask)
			{
				return _request(coordinates, mask);
			}
			auto request(const Vector2Int &coordinate, Mask mask)
			{
				return request(std::span(&coordinate, 1), mask);
			}
			auto request(const ChunkCoordinate &coordinate, Mask mask)
			{
				return request(std::span(&coordinate, 1), mask);
			}
		};

	private:
		TGenerationData _generationData;
		std::vector<Producer> _passes;
		std::mutex _admission;
		std::size_t _active = 0;
		Mask _registered = 0;

		GenerationState &_state(const Producer &producer, ChunkCoordinate coordinate, Execution &execution)
		{
			if (!producer.column)
			{
				return execution.chunk;
			}
			if constexpr (requires { _generationData.column(Vector2Int{}).generation; })
			{
				return _generationData.column(Vector2Int{coordinate.x, coordinate.z}).generation;
			}
			else
			{
				throw Exception("Column data must provide a GenerationState");
			}
		}

		Task<void>::Routine _runStage(const Producer &producer, ChunkCoordinate coordinate, std::shared_ptr<Execution> execution, WorkerPool &pool)
		{
			for (const auto &input : _passes)
			{
				if (input.output & producer.dependencies)
				{
					if (auto answer = _request(input, coordinate, execution, pool))
					{
						const Completion completion(*answer);
						if (auto failure = co_await completion)
						{
							std::rethrow_exception(failure);
						}
					}
				}
			}
			Context context(*this, execution, pool, producer.dependencies);
			std::exception_ptr failure;
			try
			{
				co_await producer.pass->apply(coordinate, context);
			} catch (...)
			{
				failure = std::current_exception();
			}
			auto dependencyFailure = co_await context._finish();
			if (!failure)
			{
				failure = std::move(dependencyFailure);
			}
			if (failure)
			{
				std::rethrow_exception(failure);
			}
		}

		std::optional<GenerationState::Answer> _request(const Producer &producer, ChunkCoordinate coordinate, const std::shared_ptr<Execution> &execution, WorkerPool &pool)
		{
			if (producer.column)
			{
				coordinate.y = 0;
			}
			return _state(producer, coordinate, *execution).request(producer.output, pool, execution, [this, &producer, coordinate, execution, &pool] {
				return _runStage(producer, coordinate, execution, pool);
			});
		}

		void _ensureIdle() const
		{
			if (_active)
			{
				throw Exception("World generation is active");
			}
		}
		template <typename TPass, typename... TArgs>
		TPass &_insert(std::size_t index, TArgs &&...args)
		{
			_ensureIdle();
			if (index > _passes.size())
			{
				throw Exception("Generator pass insertion index is out of range");
			}
			auto pass = std::make_unique<TPass>(std::forward<TArgs>(args)...);
			auto &result = *pass;
			const auto output = static_cast<const Pass &>(result).mask();
			if (!output || (_registered & output))
			{
				throw Exception("Invalid or overlapping generation mask");
			}
			const auto dependencies = static_cast<const Pass &>(result).dependencyMask();
			Mask available = 0;
			constexpr bool column = std::derived_from<TPass, ColumnPass>;
			for (std::size_t i = 0; i < index; ++i)
			{
				if (!column || _passes[i].column)
				{
					available |= _passes[i].output;
				}
			}
			if (dependencies & ~available)
			{
				throw Exception("Missing earlier generation dependency of compatible scope");
			}
			_passes.reserve(_passes.size() + 1);
			if (_generated)
			{
				_generationData.flush();
			}
			_passes.insert(_passes.begin() + index, Producer{std::move(pass), output, dependencies, column});
			_registered |= output;
			return result;
		}
		bool _generated = false;

	protected:
		template <typename... TArgs>
		explicit Generator(TArgs &&...args) :
			_generationData(std::forward<TArgs>(args)...)
		{
		}
		TGenerationData &_data() noexcept
		{
			return _generationData;
		}
		template <typename F>
		void _configure(F action)
		{
			const std::scoped_lock lock(_admission);
			_ensureIdle();
			action(_generationData);
		}
		virtual bool _prepareGenerationData(const ChunkCoordinate &, TGenerationData &)
		{
			return true;
		}
		virtual TChunk _instantiateChunk(const ChunkCoordinate &coordinate, TGenerationData &data) = 0;
		virtual void _cleanGenerationData(const ChunkCoordinate &, TGenerationData &) noexcept
		{
		}

	public:
		virtual ~Generator() = default;
		void flush()
		{
			_configure([](auto &data) {
				data.flush();
			});
		}
		template <typename TPass, typename... TArgs>
			requires std::derived_from<TPass, Pass>
		TPass &addPass(TArgs &&...args)
		{
			const std::scoped_lock lock(_admission);
			return _insert<TPass>(_passes.size(), std::forward<TArgs>(args)...);
		}
		template <typename TPass, typename... TArgs>
			requires std::derived_from<TPass, Pass>
		TPass &insertPass(std::size_t index, TArgs &&...args)
		{
			const std::scoped_lock lock(_admission);
			return _insert<TPass>(index, std::forward<TArgs>(args)...);
		}

	private:
		typename Task<std::optional<TChunk>>::Routine _generate(WorkerPool &pool, ChunkCoordinate coordinate, std::optional<TChunk> *output = nullptr)
		{
			using Failure = typename Task<std::optional<TChunk>>::Routine::Failure;
			std::optional<spk::Profiler::TimeMeasurement::Scope> measurement;
			if constexpr (requires { { _generationData.profiler() } -> std::same_as<spk::Profiler &>; })
			{
				measurement.emplace(_generationData.profiler().timeMeasurement(GenerationMeasurement));
			}
			auto execution = std::make_shared<Execution>(*this, coordinate);
			try
			{
				if (!_prepareGenerationData(coordinate, _generationData))
				{
					co_return std::nullopt;
				}
				execution->prepared = true;
				for (const auto &producer : _passes)
				{
					if (auto answer = _request(producer, coordinate, execution, pool))
					{
						const Completion completion(*answer);
						if (auto failure = co_await completion)
						{
							const auto normalized = _generationFailure(failure);
							const Failure result(normalized);
							co_return result;
						}
					}
				}
				if (output != nullptr)
				{
					output->emplace(_instantiateChunk(coordinate, _generationData));
					co_return std::nullopt;
				}
				co_return _instantiateChunk(coordinate, _generationData);
			} catch (...)
			{
				const auto captured = std::current_exception();
				const auto normalized = _generationFailure(captured);
				const Failure result(normalized);
				co_return result;
			}
		}

	public:
		[[nodiscard]] typename Task<std::optional<TChunk>>::Answer generateAsync(WorkerPool &pool, ChunkCoordinate coordinate)
		{
			return pool.submit(_generate(pool, coordinate));
		}

		[[nodiscard]] std::optional<TChunk> generate(const ChunkCoordinate &coordinate)
		{
			auto &pool = spk::services()->workerPool();
			if (pool.isWorkerThread())
			{
				throw Exception("Use generateAsync and co_await from a generation worker");
			}
			std::optional<TChunk> output;
			(void)pool.submit(_generate(pool, coordinate, &output)).get();
			return output;
		}
	};
}
