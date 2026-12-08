#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

#include "collision/collider.hpp"
#include "engine/system.hpp"

namespace spk
{
	// Common collision work for systems with different reaction policies.
	// All cached data belongs to the engine and is scoped to one update.
	class CollisionSystem3D : public System
	{
	public:
		struct SharedStatistics
		{
			std::size_t shapeCollections = 0;
			std::size_t shapeCacheHits = 0;
			std::size_t crossSystemShapeHits = 0;
			std::size_t bvhTraversals = 0;
			std::size_t bvhCacheHits = 0;
			std::size_t crossSystemBVHHits = 0;
			std::size_t candidates = 0;
		};

	private:
		friend class EngineHeadless;
		struct ShapeEntry
		{
			std::uint64_t revision;
			const CollisionSystem3D *producer;
			std::vector<Collider::ContactShape> shapes;
		};
		struct QueryKey
		{
			Geometry::AxisAlignedBox bounds;
			Collider::Filter filter;

			bool operator==(const QueryKey &other) const
			{
				return bounds == other.bounds && filter.layers == other.filter.layers && filter.tags == other.filter.tags && filter.groups == other.filter.groups;
			}
		};
		struct QueryHash
		{
			std::size_t operator()(const QueryKey &key) const noexcept;
		};
		struct QueryEntry
		{
			const CollisionSystem3D *producer;
			std::vector<const Collider *> candidates;
		};
		struct FrameCache
		{
			bool enabled = false;
			std::uint64_t bvhRevision = 0;
			SharedStatistics statistics;
			std::unordered_map<std::uint64_t, ShapeEntry> shapes;
			std::unordered_map<QueryKey, QueryEntry, QueryHash> queries;

			void begin(bool share);
			void end();
		};

	protected:
		explicit CollisionSystem3D(const std::string &name);
		virtual void _beginFrame()
		{
		}
		[[nodiscard]] virtual bool _updatesAfterSystems() const noexcept
		{
			return false;
		}
		void _updateState(UpdateContext &context) override = 0;

		[[nodiscard]] static bool _matchesFilter(const Collider &collider, const Collider::Filter &filter) noexcept;
		void _collectShapes(const Collider &collider, std::vector<Collider::ContactShape> &shapes) const;
		// Visitors must not edit the spatial index. As with the underlying BVH,
		// publish reactions only after traversal has finished.
		bool _queryCandidates(const Geometry::AxisAlignedBox &bounds, const Collider::Filter &filter, const std::function<bool(const Collider &)> &visitor) const;

	public:
		[[nodiscard]] SharedStatistics sharedStatistics() const noexcept;
	};
}
