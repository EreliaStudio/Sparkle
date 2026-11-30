#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <vector>

#include "container/capacity_pool.hpp"
#include "container/grid_2d.hpp"
#include "world/voxel/biome.hpp"

namespace spk::World::Voxel
{
	class Strata
	{
	public:
		// Common read-only interface for standalone and column-owned profiles.
		class ProfileView
		{
		public:
			virtual ~ProfileView() = default;
			[[nodiscard]] virtual std::optional<std::int64_t> firstEmptyAbove() const = 0;
			[[nodiscard]] virtual std::uint32_t voxelIDAt(double height) const = 0;
		};

		// Complete, resolved vertical profile for one horizontal world position.
		class Instance : public spk::LifeCycle, public ProfileView
		{
		private:
			struct ResolvedLayer
			{
				double bottom;
				std::uint32_t voxelID;
			};

			std::vector<ResolvedLayer> _layers;
			double _surface = 0.0;
			ReleaseContract _releaseContract;

			explicit Instance(std::size_t capacity) :
				_releaseContract(subscribeToRelease([this]() {
					_layers.clear();
					_surface = 0.0;
				}))
			{
				_layers.reserve(capacity);
			}

		public:
			using Lease = spk::CapacityPool<Instance>::Lease;

			Instance(const Instance &) = delete;
			Instance &operator=(const Instance &) = delete;

			~Instance() override
			{
				terminateLifeCycle();
			}

			[[nodiscard]] static Lease obtain(const Biome &biome, const spk::Vector2 &position, double height)
			{
				if (!std::isfinite(height))
				{
					throw spk::Exception("Voxel terrain height must be finite");
				}
				static spk::CapacityPool<Instance> pool([](std::size_t capacity) {
					return new Instance(capacity);
				});
				auto instance = pool.obtain(std::max(std::size_t{1}, biome.strata().size()));
				instance->_surface = std::floor(height);
				double bottom = instance->_surface;
				biome.sampleStrata(position, [&](const Biome::Layer &layer) {
					bottom = layer.thickness ? bottom - *layer.thickness : -std::numeric_limits<double>::infinity();
					instance->_layers.push_back({bottom, layer.voxelID});
				});
				return instance;
			}

			[[nodiscard]] std::optional<std::int64_t> firstEmptyAbove() const override
			{
				if (_layers.empty())
				{
					return {};
				}
				if (_surface < -0x1p63 || _surface >= 0x1p63)
				{
					throw spk::Exception("Terrain surface exceeds integer world coordinates");
				}
				return static_cast<std::int64_t>(_surface) + 1;
			}

			// Height is absolute. Each layer owns its upper endpoint, but not its lower endpoint.
			// ID zero represents air, including below a finite profile.
			[[nodiscard]] std::uint32_t voxelIDAt(double height) const override
			{
				if (!std::isfinite(height))
				{
					throw spk::Exception("Voxel terrain height must be finite");
				}
				if (height > _surface)
				{
					return 0;
				}
				for (const auto &layer : _layers)
				{
					if (height > layer.bottom)
					{
						return layer.voxelID;
					}
				}
				return 0;
			}
		};

		class Grid : public spk::LifeCycle
		{
		private:
			using LayerContainer = std::vector<Biome::Layer>;

		public:
			class Profile final : public ProfileView
			{
				friend class Grid;
				const LayerContainer *_layers = nullptr;
				std::size_t _offset = 0;
				std::size_t _count = 0;
				double _surface = 0.0;
				Instance::Lease _instance;

			public:
				Profile &operator=(Instance::Lease instance)
				{
					_instance = std::move(instance);
					_layers = nullptr;
					return *this;
				}

				[[nodiscard]] explicit operator bool() const noexcept
				{
					return _layers != nullptr || static_cast<bool>(_instance);
				}

				[[nodiscard]] const ProfileView *get() const noexcept
				{
					if (_instance)
					{
						return _instance.get();
					}
					return _layers != nullptr ? this : nullptr;
				}

				[[nodiscard]] const Profile *operator->() const noexcept
				{
					return this;
				}

				[[nodiscard]] std::optional<std::int64_t> firstEmptyAbove() const override
				{
					if (_instance)
					{
						return _instance->firstEmptyAbove();
					}
					if (_count == 0)
					{
						return {};
					}
					if (_surface < -0x1p63 || _surface >= 0x1p63)
					{
						throw spk::Exception("Terrain surface exceeds integer world coordinates");
					}
					return static_cast<std::int64_t>(_surface) + 1;
				}

				[[nodiscard]] std::uint32_t voxelIDAt(double height) const override
				{
					if (_instance)
					{
						return _instance->voxelIDAt(height);
					}
					if (!std::isfinite(height))
					{
						throw spk::Exception("Voxel terrain height must be finite");
					}
					if (height > _surface || !_layers)
					{
						return 0;
					}
					double bottom = _surface;
					for (std::size_t i = 0; i < _count; ++i)
					{
						const auto &layer = (*_layers)[_offset + i];
						bottom = layer.thickness ? bottom - *layer.thickness : -std::numeric_limits<double>::infinity();
						if (height > bottom)
						{
							return layer.voxelID;
						}
					}
					return 0;
				}
			};

			using Lease = spk::Pool<Grid>::Lease;

		private:
			using ProfileGrid = spk::Grid2D<Profile>;
			typename ProfileGrid::Lease _profiles;
			LayerContainer _layerContainer;
			struct SharedProfile
			{
				const Biome *biome;
				std::size_t offset;
				std::size_t count;
				bool constant;
			};
			std::vector<SharedProfile> _sharedProfileContainer;
			ReleaseContract _releaseContract;

			Grid() :
				_releaseContract(subscribeToRelease([this]() {
					_profiles = {};
					_layerContainer.clear();
					_sharedProfileContainer.clear();
				}))
			{
			}

			[[nodiscard]] static bool _isConstant(const Biome &biome)
			{
				for (const auto &stratum : biome.strata())
				{
					if (stratum.materials.size() != 1 ||
						!std::holds_alternative<Biome::Stratum::Distribution::Weighted>(stratum.distribution) ||
						std::holds_alternative<Biome::Stratum::Thickness::Variable>(stratum.thickness))
					{
						return false;
					}
				}
				return true;
			}

		public:
			Grid(const Grid &) = delete;
			Grid &operator=(const Grid &) = delete;

			~Grid() override
			{
				terminateLifeCycle();
			}

			[[nodiscard]] static Lease obtain(const spk::Vector2UInt &size)
			{
				static spk::Pool<Grid> pool([]() {
					return new Grid();
				});
				return pool.obtain([&](Grid &grid) {
					grid._profiles = ProfileGrid::obtain(size);
				});
			}

			[[nodiscard]] const spk::Vector2UInt &size() const noexcept
			{
				return _profiles->size();
			}
			[[nodiscard]] std::size_t count() const noexcept
			{
				return _profiles->count();
			}
			[[nodiscard]] std::size_t capacity() const noexcept
			{
				return _profiles->capacity();
			}
			[[nodiscard]] Profile &at(const spk::Vector2UInt &position)
			{
				return _profiles->at(position);
			}
			[[nodiscard]] const Profile &at(const spk::Vector2UInt &position) const
			{
				return _profiles->at(position);
			}
			[[nodiscard]] Profile &operator[](const spk::Vector2UInt &position)
			{
				return at(position);
			}
			[[nodiscard]] const Profile &operator[](const spk::Vector2UInt &position) const
			{
				return at(position);
			}
			[[nodiscard]] auto begin() noexcept
			{
				return _profiles->begin();
			}
			[[nodiscard]] auto end() noexcept
			{
				return _profiles->end();
			}
			[[nodiscard]] auto begin() const noexcept
			{
				return _profiles->cbegin();
			}
			[[nodiscard]] auto end() const noexcept
			{
				return _profiles->cend();
			}

			void resolve(Profile &profile, const Biome &biome, const spk::Vector2 &position, double height)
			{
				if (!std::isfinite(height))
				{
					throw spk::Exception("Voxel terrain height must be finite");
				}
				if (!std::isfinite(position.x) || !std::isfinite(position.y))
				{
					throw spk::Exception("Voxel biome stratum position must be finite");
				}
				auto entry = std::find_if(_sharedProfileContainer.begin(), _sharedProfileContainer.end(), [&](const SharedProfile &candidate) {
					return candidate.biome == &biome;
				});
				if (entry == _sharedProfileContainer.end())
				{
					_sharedProfileContainer.push_back({&biome, 0, 0, _isConstant(biome)});
					entry = std::prev(_sharedProfileContainer.end());
					if (entry->constant)
					{
						entry->offset = _layerContainer.size();
						biome.sampleStrata(position, [&](const Biome::Layer &layer) {
							_layerContainer.push_back(layer);
						});
						entry->count = _layerContainer.size() - entry->offset;
					}
				}
				std::size_t offset = entry->offset;
				std::size_t count = entry->count;
				if (!entry->constant)
				{
					offset = _layerContainer.size();
					biome.sampleStrata(position, [&](const Biome::Layer &layer) {
						_layerContainer.push_back(layer);
					});
					count = _layerContainer.size() - offset;
				}
				profile._instance = {};
				profile._layers = &_layerContainer;
				profile._offset = offset;
				profile._count = count;
				profile._surface = std::floor(height);
			}
		};

		template <typename TChunk, typename TGenerationData, std::size_t TCapacity = 4>
		class GenerationPass;

		template <typename TChunk, typename TGenerationData>
		class ApplicationPass;
	};
}
