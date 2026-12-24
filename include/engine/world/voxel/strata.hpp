#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <vector>

#include "core/container/capacity_pool.hpp"
#include "core/geometry/grid_2d.hpp"
#include "engine/world/voxel/biome.hpp"

namespace spk::World::Voxel
{
	class Strata
	{
	public:
		class Grid : public spk::LifeCycle
		{
		private:
			using LayerContainer = std::vector<Biome::Layer>;

		public:
			class Profile
			{
				friend class Grid;
				const LayerContainer *_layers = nullptr;
				std::size_t _offset = 0;
				std::size_t _count = 0;
				double _surface = 0.0;

			public:
				[[nodiscard]] explicit operator bool() const noexcept
				{
					return _layers != nullptr;
				}

				[[nodiscard]] const Profile *get() const noexcept
				{
					return _layers != nullptr ? this : nullptr;
				}

				[[nodiscard]] const Profile *operator->() const noexcept
				{
					return this;
				}

				[[nodiscard]] std::optional<std::int64_t> firstEmptyAbove() const
				{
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

				// Visit non-air vertical intervals [begin, end) in local chunk coordinates.
				template <typename TVisitor>
				void visitRanges(std::int64_t origin, std::uint32_t height, TVisitor &&visitor) const
				{
					if (!_layers || _count == 0 || height == 0)
					{
						return;
					}
					const auto upperBound = [&](double boundary, std::uint32_t end) {
						if (end == 0 || boundary < static_cast<double>(origin))
						{
							return 0u;
						}
						if (boundary >= static_cast<double>(origin + end - 1))
						{
							return end;
						}
						std::uint32_t first = 0;
						while (first < end)
						{
							const auto middle = first + (end - first) / 2;
							if (static_cast<double>(origin + middle) <= boundary)
							{
								first = middle + 1;
							}
							else
							{
								end = middle;
							}
						}
						return first;
					};
					double bottom = _surface;
					auto end = upperBound(bottom, height);
					for (std::size_t i = 0; i < _count && end != 0; ++i)
					{
						const auto &layer = (*_layers)[_offset + i];
						bottom = layer.thickness ? bottom - *layer.thickness : -std::numeric_limits<double>::infinity();
						const auto begin = upperBound(bottom, end);
						if (begin < end)
						{
							visitor(begin, end, layer.voxelID);
						}
						end = begin;
					}
				}

				[[nodiscard]] std::uint32_t voxelIDAt(double height) const
				{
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

			// Profiles share layers only while the biome definitions remain unchanged during this grid's generation.
			[[nodiscard]] std::size_t _appendLayers(const Biome &biome, const spk::Vector2 &position)
			{
				const auto offset = _layerContainer.size();
				try
				{
					biome.sampleStrata(position, [&](const Biome::Layer &layer) {
						_layerContainer.push_back(layer);
					});
				} catch (...)
				{
					_layerContainer.resize(offset);
					throw;
				}
				return _layerContainer.size() - offset;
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
					const bool constant = _isConstant(biome);
					const auto offset = _layerContainer.size();
					const auto count = constant ? _appendLayers(biome, position) : 0;
					_sharedProfileContainer.push_back({&biome, offset, count, constant});
					entry = std::prev(_sharedProfileContainer.end());
				}
				std::size_t offset = entry->offset;
				std::size_t count = entry->count;
				if (!entry->constant)
				{
					offset = _layerContainer.size();
					count = _appendLayers(biome, position);
				}
				profile._layers = &_layerContainer;
				profile._offset = offset;
				profile._count = count;
				profile._surface = std::floor(height);
			}

			void resolve(const spk::Vector2UInt &local, const Biome &biome, const spk::Vector2 &position, double height)
			{
				resolve(at(local), biome, position, height);
			}
		};

		template <typename TChunk, typename TGenerationData, std::size_t TCapacity = 4>
		class GenerationPass;

		template <typename TChunk, typename TGenerationData>
		class ApplicationPass;
	};
}
