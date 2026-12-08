#include "engine/collision_system3d.hpp"

#include <type_traits>
#include <utility>

#include "engine/engine_headless.hpp"
#include "system/services.hpp"

namespace spk
{
	CollisionSystem3D::CollisionSystem3D(const std::string &name) :
		System(name)
	{
	}

	std::size_t CollisionSystem3D::QueryHash::operator()(const QueryKey &key) const noexcept
	{
		std::size_t hash = 0;
		const auto combine = [&hash](const auto &value) {
			using Value = std::decay_t<decltype(value)>;
			hash ^= std::hash<Value>{}(value) + std::size_t{0x9e3779b9} + (hash << 6) + (hash >> 2);
		};
		combine(key.bounds.minimum.x);
		combine(key.bounds.minimum.y);
		combine(key.bounds.minimum.z);
		combine(key.bounds.maximum.x);
		combine(key.bounds.maximum.y);
		combine(key.bounds.maximum.z);
		combine(key.filter.layers);
		combine(key.filter.tags);
		combine(key.filter.groups);
		return hash;
	}

	void CollisionSystem3D::FrameCache::begin(bool share)
	{
		end();
		statistics = {};
		enabled = share;
	}

	void CollisionSystem3D::FrameCache::end()
	{
		shapes.clear();
		queries.clear();
		enabled = false;
	}

	bool CollisionSystem3D::_matchesFilter(const Collider &collider, const Collider::Filter &filter) noexcept
	{
		return (!filter.layers || (*filter.layers & collider.layerMask()).any()) &&
			   (!filter.tags || (*filter.tags & collider.tagMask()).any()) &&
			   (!filter.groups || (*filter.groups & collider.groupMask()).any());
	}

	void CollisionSystem3D::_collectShapes(const Collider &collider, std::vector<Collider::ContactShape> &shapes) const
	{
		auto &cache = engine()->_collisionFrame;
		if (!cache.enabled)
		{
			++cache.statistics.shapeCollections;
			collider._collectContactShapes(shapes);
			return;
		}
		auto found = cache.shapes.find(collider._contactId);
		if (found == cache.shapes.end() || found->second.revision != collider._shapeRevision)
		{
			ShapeEntry entry{collider._shapeRevision, this, {}};
			collider._collectContactShapes(entry.shapes);
			++cache.statistics.shapeCollections;
			found = cache.shapes.insert_or_assign(collider._contactId, std::move(entry)).first;
		}
		else
		{
			++cache.statistics.shapeCacheHits;
			if (found->second.producer != this)
			{
				++cache.statistics.crossSystemShapeHits;
			}
		}
		shapes.insert(shapes.end(), found->second.shapes.begin(), found->second.shapes.end());
	}

	bool CollisionSystem3D::_queryCandidates(const Geometry::AxisAlignedBox &bounds, const Collider::Filter &filter, const std::function<bool(const Collider &)> &visitor) const
	{
		auto &cache = engine()->_collisionFrame;
		const auto &index = engine()->_collisionBVH;
		if (!cache.enabled)
		{
			++cache.statistics.bvhTraversals;
			return services(engine())->colliders->query(bounds, filter, [&](const Collider &collider) {
				++cache.statistics.candidates;
				return visitor(collider);
			});
		}
		if (cache.bvhRevision != index.revision())
		{
			cache.queries.clear();
			cache.bvhRevision = index.revision();
		}
		// Raw BVH candidates are cached, not activation or reactions. Active
		// state is checked on every use, even without an index revision.
		const QueryKey key{bounds, filter};
		auto found = cache.queries.find(key);
		if (found == cache.queries.end())
		{
			QueryEntry entry{this, {}};
			++cache.statistics.bvhTraversals;
			index.query(bounds, filter, [&](const Geometry::BVH::Leaf &leaf) {
				entry.candidates.push_back(&static_cast<const Collider &>(leaf));
				return true;
			});
			found = cache.queries.emplace(key, std::move(entry)).first;
		}
		else
		{
			++cache.statistics.bvhCacheHits;
			if (found->second.producer != this)
			{
				++cache.statistics.crossSystemBVHHits;
			}
		}
		for (const auto *candidate : found->second.candidates)
		{
			if (candidate->isEffectivelyActive())
			{
				++cache.statistics.candidates;
				if (!visitor(*candidate))
				{
					return false;
				}
			}
		}
		return true;
	}

	CollisionSystem3D::SharedStatistics CollisionSystem3D::sharedStatistics() const noexcept
	{
		return engine() == nullptr ? SharedStatistics{} : engine()->_collisionFrame.statistics;
	}
}
