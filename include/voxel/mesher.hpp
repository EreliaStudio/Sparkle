#pragma once

#include <cstdint>

#include "voxel/cell.hpp"
#include "voxel/geometry.hpp"
#include "voxel/occlusion/cache.hpp"
#include "voxel/volume.hpp"

namespace spk::Voxel
{
	class Mesher
	{
	private:
		Occlusion::Cache *_cache = nullptr;
		float _tolerance = 1.0e-5f;

		[[nodiscard]] Geometry _bake(const Volume &volume, const Definition::Registry &registry, bool depthOnly) const;

	protected:
		struct OutsideCell
		{
			enum class State
			{
				Empty,
				Occupied,
				Unknown
			};

			State state = State::Empty;
			Cell cell{};
		};

		[[nodiscard]] virtual OutsideCell outsideCell(
			spk::Vector3UInt position,
			Shape::Face direction,
			const Definition::Registry &registry) const;

	public:
		class PhysicalPolicy
		{
		private:
			friend class Mesher;
			Definition::Registry _source;
			Definition::Registry _physical;
			bool _sharesShadow;

		public:
			explicit PhysicalPolicy(const Definition::Registry &registry);
			[[nodiscard]] bool sharesShadow() const noexcept;
			[[nodiscard]] const Definition::Registry &definitions() const noexcept
			{
				return _source;
			}
			[[nodiscard]] bool matches(const Definition::Registry &registry) const noexcept
			{
				return _source.sharesStorage(registry);
			}
		};

		struct Products
		{
			Geometry visual;
			spk::TriangleMesh physical;
		};

		virtual ~Mesher() = default;

		void attachCache(Occlusion::Cache &cache) noexcept;
		void detachCache() noexcept;
		void setTolerance(float tolerance);
		[[nodiscard]] float tolerance() const noexcept;
		[[nodiscard]] Geometry bake(const Volume &volume, const Definition::Registry &registry) const;
		[[nodiscard]] spk::TriangleMesh bakePhysical(const Volume &volume, const PhysicalPolicy &policy) const;
		[[nodiscard]] Products bakeWithPhysics(const Volume &volume, const PhysicalPolicy &policy) const;
	};
}
