#pragma once
#include "threading/task_group.hpp"
#include "world/chunk_coordinate.hpp"
#include "world/generation_state.hpp"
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
			virtual void apply(const ChunkCoordinate &coordinate, Context &context) = 0;
		};
		class ColumnPass : public Pass
		{
		protected:
			virtual void _applyColumn(const Vector2Int &coordinate, Context &context) = 0;

		public:
			void apply(const ChunkCoordinate &coordinate, Context &context) final
			{
				_applyColumn({coordinate.x, coordinate.z}, context);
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
			ChunkCoordinate coordinate;
			GenerationState chunk;
		};

	public:
		class Context
		{
			friend class Generator;
			Generator &_generator;
			Execution &_execution;
			Mask _dependencies;
			std::vector<GenerationState::Answer> _answers;
			Context(Generator &generator, Execution &execution, Mask dependencies) :
				_generator(generator),
				_execution(execution),
				_dependencies(dependencies)
			{
			}
			void _finish()
			{
				for (const auto &answer : _answers)
				{
					answer.get();
				}
			}
			template <typename Coordinate>
			auto _request(std::span<const Coordinate> coordinates, Mask mask)
			{
				if ((mask & ~_dependencies) != 0)
				{
					throw Exception("Requested undeclared generation dependency");
				}
				TaskGroup<void> group;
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
						if (!producer.column && target != _execution.coordinate)
						{
							throw Exception("Chunk scratch is available only for the requested chunk");
						}
						auto answer = _generator._request(producer, target, _execution, producer.column);
						if (!answer)
						{
							continue;
						}
						try
						{
							_answers.push_back(*answer);
						} catch (...)
						{
							answer->wait();
							throw;
						}
						group.add(*answer);
					}
				}
				return std::move(group).answer();
			}

		public:
			Context(const Context &) = delete;
			~Context()
			{
				for (const auto &answer : _answers)
				{
					answer.wait();
				}
			}
			TGenerationData &data() const noexcept
			{
				return _generator._generationData;
			}
			Generator &generator() const noexcept
			{
				return _generator;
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

		std::optional<GenerationState::Answer> _request(const Producer &producer, ChunkCoordinate coordinate, Execution &execution, bool asynchronous)
		{
			if (producer.column)
			{
				coordinate.y = 0;
			}
			return _state(producer, coordinate, execution).request(producer.output, asynchronous, [this, &producer, coordinate, &execution] {
				for (const auto &input : _passes)
				{
					if (input.output & producer.dependencies)
					{
						if (auto answer = _request(input, coordinate, execution, false))
						{
							answer->get();
						}
					}
				}
				Context context(*this, execution, producer.dependencies);
				producer.pass->apply(coordinate, context);
				context._finish();
			});
		}

		struct Admission
		{
			Generator &owner;
			explicit Admission(Generator &generator) :
				owner(generator)
			{
				const std::scoped_lock lock(owner._admission);
				++owner._active;
				owner._generated = true;
			}
			~Admission()
			{
				const std::scoped_lock lock(owner._admission);
				--owner._active;
			}
		};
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

		[[nodiscard]] std::optional<TChunk> generate(const ChunkCoordinate &coordinate)
		{
			Admission admission(*this);
			try
			{
				if (!_prepareGenerationData(coordinate, _generationData))
				{
					return std::nullopt;
				}
				struct Cleanup
				{
					Generator &owner;
					const ChunkCoordinate &coordinate;
					~Cleanup()
					{
						owner._cleanGenerationData(coordinate, owner._generationData);
					}
				} cleanup{*this, coordinate};
				Execution execution{coordinate, {}};
				for (const auto &producer : _passes)
				{
					if (auto answer = _request(producer, coordinate, execution, false))
					{
						answer->get();
					}
				}
				return _instantiateChunk(coordinate, _generationData);
			} catch (const Exception &)
			{
				throw;
			} catch (...)
			{
				throw Exception("Chunk generation failed", std::current_exception());
			}
		}
	};
}
