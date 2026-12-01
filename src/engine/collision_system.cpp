#include "collision/collision_system.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>
#include <utility>

#include "engine/transform3d.hpp"
#include "geometry/bounds.hpp"
#include "math/matrix.hpp"

namespace spk
{
	namespace
	{
		using Vector = Geometry::Vector;
		using Intersection = Geometry::RayIntersection;
		using IntersectionStatus = Intersection::Status;

		[[nodiscard]] bool finite(const Vector &v)
		{
			return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
		}

		[[nodiscard]] Vector multiply(const Vector &v, double scalar)
		{
			return v * Vector{scalar, scalar, scalar};
		}

		[[nodiscard]] CollisionSystem::Status combine(CollisionSystem::Status a, CollisionSystem::Status b)
		{
			if (a == CollisionSystem::Status::Indeterminate || b == CollisionSystem::Status::Indeterminate)
			{
				return CollisionSystem::Status::Indeterminate;
			}
			if (a == CollisionSystem::Status::IncompleteCoverage || b == CollisionSystem::Status::IncompleteCoverage)
			{
				return CollisionSystem::Status::IncompleteCoverage;
			}
			if (a == CollisionSystem::Status::Unsupported || b == CollisionSystem::Status::Unsupported)
			{
				return CollisionSystem::Status::Unsupported;
			}
			return CollisionSystem::Status::Complete;
		}

		[[nodiscard]] bool closer(const CollisionSystem::Hit &a, const CollisionSystem::Hit &b)
		{
			if (a.intersection.distance != b.intersection.distance)
			{
				return a.intersection.distance < b.intersection.distance;
			}
			return a.collider < b.collider;
		}
	}

	// Scene-level median BVH. Unbounded/invalid proxies stay in the
	// fallback container: the broad phase must not certify them as misses.
	class CollisionSystem::SceneIndex
	{
	private:
		using Bounds = Geometry::AxisAlignedBox;

		struct Entry
		{
			Bounds bounds;
			Vector center;
			std::size_t proxy;
		};

		struct Node
		{
			Bounds bounds;
			std::size_t first = 0;
			std::size_t count = 0;
			std::size_t left = 0;
			std::size_t right = 0;
		};

		std::vector<Entry> _entryContainer;
		std::vector<Node> _nodeContainer;
		std::vector<std::size_t> _fallbackContainer;

		[[nodiscard]] static double coordinate(const Vector &point, std::size_t axis)
		{
			return axis == 0 ? point.x : (axis == 1 ? point.y : point.z);
		}

		[[nodiscard]] static Vector minimum(const Vector &a, const Vector &b)
		{
			return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
		}

		[[nodiscard]] static Vector maximum(const Vector &a, const Vector &b)
		{
			return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
		}

		[[nodiscard]] std::size_t _build(std::size_t first, std::size_t count)
		{
			auto bounds = _entryContainer[first].bounds;
			auto low = _entryContainer[first].center;
			auto high = low;
			for (std::size_t i = first + 1; i < first + count; ++i)
			{
				const auto &entry = _entryContainer[i];
				bounds.minimum = minimum(bounds.minimum, entry.bounds.minimum);
				bounds.maximum = maximum(bounds.maximum, entry.bounds.maximum);
				low = minimum(low, entry.center);
				high = maximum(high, entry.center);
			}
			const auto index = _nodeContainer.size();
			_nodeContainer.push_back(Node{bounds});
			constexpr std::size_t leafSize = 8;
			if (count <= leafSize)
			{
				_nodeContainer[index].first = first;
				_nodeContainer[index].count = count;
				return index;
			}
			const auto extent = high - low;
			std::size_t axis = extent.y > extent.x ? 1 : 0;
			if (extent.z > coordinate(extent, axis))
			{
				axis = 2;
			}
			const auto middle = first + count / 2;
			const auto compare = [axis](const Entry &a, const Entry &b) {
				const auto x = coordinate(a.center, axis);
				const auto y = coordinate(b.center, axis);
				return x == y ? a.proxy < b.proxy : x < y;
			};
			std::nth_element(_entryContainer.begin() + first, _entryContainer.begin() + middle, _entryContainer.begin() + first + count, compare);
			const auto left = _build(first, middle - first);
			const auto right = _build(middle, first + count - middle);
			_nodeContainer[index].left = left;
			_nodeContainer[index].right = right;
			return index;
		}

		template <typename TIntersects>
		[[nodiscard]] std::vector<std::size_t> _query(const TIntersects &intersects) const
		{
			auto result = _fallbackContainer;
			if (!_nodeContainer.empty())
			{
				std::array<std::size_t, std::numeric_limits<std::size_t>::digits + 1> stack{};
				std::size_t count = 1;
				while (count != 0)
				{
					const auto &node = _nodeContainer[stack[--count]];
					if (!intersects(node.bounds))
					{
						continue;
					}
					if (node.count == 0)
					{
						stack[count++] = node.right;
						stack[count++] = node.left;
						continue;
					}
					for (std::size_t i = node.first; i < node.first + node.count; ++i)
					{
						const auto &entry = _entryContainer[i];
						if (intersects(entry.bounds))
						{
							result.push_back(entry.proxy);
						}
					}
				}
			}
			// Preserve the linear reference ordering, including equal hits,
			// trigger/region results and the representative any-hit result.
			std::sort(result.begin(), result.end());
			return result;
		}

	public:
		explicit SceneIndex(const std::vector<std::optional<Bounds>> &bounds)
		{
			_entryContainer.reserve(bounds.size());
			for (std::size_t i = 0; i < bounds.size(); ++i)
			{
				if (!bounds[i])
				{
					_fallbackContainer.push_back(i);
					continue;
				}
				const auto &box = *bounds[i];
				_entryContainer.push_back({box, multiply(box.minimum, 0.5) + multiply(box.maximum, 0.5), i});
			}
			if (!_entryContainer.empty())
			{
				_nodeContainer.reserve(_entryContainer.size() / 2 + 1);
				(void)_build(0, _entryContainer.size());
			}
		}

		[[nodiscard]] std::vector<std::size_t> query(const Geometry::Ray &ray) const
		{
			return _query([&](const Bounds &box) {
				return Geometry::RayIntersectionAlgorithm::intersect(ray, box).status != IntersectionStatus::Miss;
			});
		}

		[[nodiscard]] std::vector<std::size_t> query(const Bounds &bounds) const
		{
			return _query([&](const Bounds &box) {
				return box.minimum.x <= bounds.maximum.x && box.maximum.x >= bounds.minimum.x && box.minimum.y <= bounds.maximum.y && box.maximum.y >= bounds.minimum.y && box.minimum.z <= bounds.maximum.z && box.maximum.z >= bounds.minimum.z;
			});
		}

		[[nodiscard]] std::size_t allocatedBytes() const noexcept
		{
			return _entryContainer.capacity() * sizeof(Entry) + _nodeContainer.capacity() * sizeof(Node) + _fallbackContainer.capacity() * sizeof(std::size_t);
		}
	};

	CollisionSystem::CollisionSystem() :
		System("Collision system")
	{
	}

	void CollisionSystem::attach(EngineHeadless *engine)
	{
		if (context() == engine)
		{
			return;
		}
		_removalContract.resign();
		_keyCollection.clear();
		_meshIndexCollection.clear();
		_world = _nextWorld.fetch_add(1, std::memory_order_relaxed);
		_nextSerial = 1;
		_stamp = 0;
		System::attach(engine);
		if (engine != nullptr)
		{
			// A registry callback can run during base destruction. Never inspect
			// the component here: only retire its identity.
			_removalContract = ColliderRegistry::instance().subscribeToRemoval(engine, [this](EngineHeadless *const &, Collider *collider) {
				_keyCollection.erase(collider);
			});
		}
	}

	std::optional<CollisionSystem::Pose> CollisionSystem::_capturePose(const Collider &collider)
	{
		const auto *owner = collider.owner();
		if (owner == nullptr)
		{
			return std::nullopt;
		}
		const auto &matrix = owner->transform().modelMatrix();
		for (std::size_t column = 0; column < 4; ++column)
		{
			for (std::size_t row = 0; row < 4; ++row)
			{
				if (!std::isfinite(matrix[column][row]))
				{
					return std::nullopt;
				}
			}
		}
		if (matrix[0][3] != 0.0f || matrix[1][3] != 0.0f || matrix[2][3] != 0.0f || matrix[3][3] != 1.0f)
		{
			return std::nullopt;
		}
		std::array<Vector, 3> axes;
		std::array<double, 3> lengths;
		for (std::size_t i = 0; i < 3; ++i)
		{
			const Vector axis{matrix[i][0], matrix[i][1], matrix[i][2]};
			lengths[i] = std::hypot(axis.x, axis.y, axis.z);
			if (lengths[i] == 0.0 || !std::isfinite(lengths[i]))
			{
				return std::nullopt;
			}
			axes[i] = axis / Vector{lengths[i], lengths[i], lengths[i]};
		}
		// Source matrices use float. Reject shear, reflection and nonuniform
		// scaling rather than silently converting a sphere to a different shape.
		constexpr double tolerance = 1e-5;
		for (std::size_t i = 1; i < 3; ++i)
		{
			if (std::abs(lengths[i] - lengths[0]) > tolerance * lengths[0])
			{
				return std::nullopt;
			}
		}
		if (std::abs(axes[0].dot(axes[1])) > tolerance || std::abs(axes[0].dot(axes[2])) > tolerance || std::abs(axes[1].dot(axes[2])) > tolerance || axes[0].cross(axes[1]).dot(axes[2]) < 1.0 - tolerance)
		{
			return std::nullopt;
		}

		const auto &local = collider.center();
		const Vector center = Vector{matrix[3][0], matrix[3][1], matrix[3][2]} + multiply(axes[0], lengths[0] * local.x) + multiply(axes[1], lengths[1] * local.y) + multiply(axes[2], lengths[2] * local.z);
		if (!finite(center))
		{
			return std::nullopt;
		}
		const auto rotation = Matrix4x4::rotation(collider.orientation());
		std::array<Vector, 3> rotated;
		for (std::size_t i = 0; i < 3; ++i)
		{
			const auto axis = multiply(axes[0], rotation[i][0]) + multiply(axes[1], rotation[i][1]) + multiply(axes[2], rotation[i][2]);
			const double length = std::hypot(axis.x, axis.y, axis.z);
			if (length == 0.0 || !std::isfinite(length))
			{
				return std::nullopt;
			}
			rotated[i] = axis / Vector{length, length, length};
		}
		// Restore an orthonormal frame after float-matrix roundoff.
		const auto second = rotated[1] - multiply(rotated[0], rotated[1].dot(rotated[0]));
		const double secondLength = std::hypot(second.x, second.y, second.z);
		if (secondLength == 0.0 || !std::isfinite(secondLength))
		{
			return std::nullopt;
		}
		rotated[1] = second / Vector{secondLength, secondLength, secondLength};
		rotated[2] = rotated[0].cross(rotated[1]);
		return Pose{center, rotated, lengths[0]};
	}

	CollisionSystem::View CollisionSystem::capture(IndexPolicy policy)
	{
		if (engine() == nullptr)
		{
			throw Exception("CollisionSystem must be attached to an engine before capture");
		}
		const auto &registered = ColliderRegistry::instance().elements(engine());
		std::vector<Collider *> colliderContainer(registered.begin(), registered.end());
		std::sort(colliderContainer.begin(), colliderContainer.end(), [](const Collider *a, const Collider *b) {
			return a->_constructionOrder < b->_constructionOrder;
		});
		auto proxies = std::make_shared<std::vector<Proxy>>();
		proxies->reserve(colliderContainer.size());
		std::unordered_map<const Entity3D *, std::uint64_t> ownerCollection;
		decltype(_meshIndexCollection) nextMeshIndexCollection;
		std::size_t meshCookCount = 0;
		for (auto *collider : colliderContainer)
		{
			const auto [it, inserted] = _keyCollection.try_emplace(collider, Key{_world, _nextSerial});
			if (inserted)
			{
				++_nextSerial;
			}
			if (!collider->isEffectivelyActive() || collider->owner() == nullptr)
			{
				continue;
			}
			auto shape = collider->_captureShape();
			std::shared_ptr<const Geometry::TriangleMeshIndex> meshIndex;
			if (const auto *mesh = std::get_if<TriangleMesh>(&shape); mesh != nullptr)
			{
				if (mesh->empty())
				{
					continue;
				}
				const auto identifier = mesh->identifier();
				auto &entry = nextMeshIndexCollection[identifier];
				if (!entry)
				{
					const auto previous = _meshIndexCollection.find(identifier);
					if (previous != _meshIndexCollection.end())
					{
						entry = previous->second;
					}
					else
					{
						entry = std::make_shared<const Geometry::TriangleMeshIndex>(*mesh);
						++meshCookCount;
					}
				}
				meshIndex = entry;
			}
			const auto ownerGroup = ownerCollection.try_emplace(collider->owner(), it->second.serial).first->second;
			proxies->push_back(Proxy{it->second, collider->revision(), collider->category(), collider->mask(), ownerGroup, collider->mode(), _capturePose(*collider), std::move(shape), std::move(meshIndex)});
		}
		std::sort(proxies->begin(), proxies->end(), [](const Proxy &a, const Proxy &b) {
			return a.key < b.key;
		});
		View view;
		if (policy == IndexPolicy::Indexed || (policy == IndexPolicy::Automatic && proxies->size() >= 128))
		{
			std::vector<std::optional<Geometry::AxisAlignedBox>> bounds;
			bounds.reserve(proxies->size());
			for (const auto &proxy : *proxies)
			{
				bounds.push_back(View::_proxyBounds(proxy));
			}
			view._sceneIndex = std::make_shared<const SceneIndex>(bounds);
		}
		view._proxyContainer = std::move(proxies);
		const auto &sources = Registry<CoverageSource, EngineHeadless *>::instance().elements(engine());
		for (const auto *source : sources)
		{
			if (auto coverage = source->captureCoverage())
			{
				view._coverageContainer.push_back(std::move(coverage));
			}
		}
		view._world = _world;
		view._stamp = ++_stamp;
		view._meshCookCount = meshCookCount;
		_meshIndexCollection.swap(nextMeshIndexCollection);
		return view;
	}

	Collider *CollisionSystem::resolve(Key key) const noexcept
	{
		if (key.world != _world || engine() == nullptr)
		{
			return nullptr;
		}
		for (const auto &[collider, current] : _keyCollection)
		{
			if (current == key)
			{
				return collider;
			}
		}
		return nullptr;
	}

	std::optional<CollisionSystem::Key> CollisionSystem::key(const Collider &collider) const noexcept
	{
		for (const auto &[registered, current] : _keyCollection)
		{
			if (registered == &collider)
			{
				return current;
			}
		}
		return std::nullopt;
	}

	CollisionSystem::RaycastResult CollisionSystem::raycast(const Geometry::Ray &ray)
	{
		return capture(IndexPolicy::Linear).raycast(ray);
	}

	std::uint64_t CollisionSystem::View::stamp() const noexcept
	{
		return _stamp;
	}

	std::uint64_t CollisionSystem::View::world() const noexcept
	{
		return _world;
	}

	std::size_t CollisionSystem::View::size() const noexcept
	{
		return _proxyContainer ? _proxyContainer->size() : 0;
	}

	std::size_t CollisionSystem::View::meshCookCount() const noexcept
	{
		return _meshCookCount;
	}

	bool CollisionSystem::View::indexed() const noexcept
	{
		return static_cast<bool>(_sceneIndex);
	}

	std::size_t CollisionSystem::View::sceneIndexBytes() const noexcept
	{
		return _sceneIndex ? _sceneIndex->allocatedBytes() : 0;
	}

	std::optional<std::vector<std::size_t>> CollisionSystem::View::_candidates(const Geometry::Ray &ray) const
	{
		return _sceneIndex ? std::optional{_sceneIndex->query(ray)} : std::nullopt;
	}

	std::optional<std::vector<std::size_t>> CollisionSystem::View::_candidates(const Geometry::AxisAlignedBox &bounds) const
	{
		return _sceneIndex ? std::optional{_sceneIndex->query(bounds)} : std::nullopt;
	}

	std::optional<Geometry::AxisAlignedBox> CollisionSystem::View::_proxyBounds(const Proxy &proxy)
	{
		if (!proxy.pose)
		{
			return std::nullopt;
		}
		std::optional<Geometry::AxisAlignedBox> result;
		if (const auto region = _worldRegion(proxy))
		{
			const auto boundsOf = [](const auto &shape) {
				return Geometry::BoundsAlgorithm::bounds(shape);
			};
			result = std::visit(boundsOf, *region);
		}
		else if (const auto *mesh = std::get_if<TriangleMesh>(&proxy.shape))
		{
			const auto &pose = *proxy.pose;
			const auto &local = mesh->bounds();
			const Vector low = local.minimum;
			const Vector high = local.maximum;
			const auto center = multiply(low, 0.5) + multiply(high, 0.5);
			const auto half = multiply(high - low, 0.5 * pose.scale);
			const auto world = pose.center + multiply(pose.axis[0], center.x * pose.scale) + multiply(pose.axis[1], center.y * pose.scale) + multiply(pose.axis[2], center.z * pose.scale);
			const Vector extent{
				std::abs(pose.axis[0].x) * half.x + std::abs(pose.axis[1].x) * half.y + std::abs(pose.axis[2].x) * half.z,
				std::abs(pose.axis[0].y) * half.x + std::abs(pose.axis[1].y) * half.y + std::abs(pose.axis[2].y) * half.z,
				std::abs(pose.axis[0].z) * half.x + std::abs(pose.axis[1].z) * half.y + std::abs(pose.axis[2].z) * half.z};
			result = Geometry::BoundsAlgorithm::expanded(world, world, extent);
		}
		if (!result)
		{
			return std::nullopt;
		}
		// Expand conservatively for transform/bounds arithmetic roundoff.
		const auto &a = result->minimum;
		const auto &b = result->maximum;
		const auto magnitude = std::max({1.0, std::abs(a.x), std::abs(a.y), std::abs(a.z), std::abs(b.x), std::abs(b.y), std::abs(b.z)});
		const auto pad = magnitude * std::numeric_limits<double>::epsilon() * 64.0;
		return Geometry::BoundsAlgorithm::expanded(a, b, {pad, pad, pad});
	}

	bool CollisionSystem::View::_covers(const Geometry::Ray &ray) const
	{
		return std::all_of(_coverageContainer.begin(), _coverageContainer.end(), [&](const auto &coverage) {
			return coverage->coversRay(ray);
		});
	}

	bool CollisionSystem::View::_covers(const Region &region) const
	{
		return std::all_of(_coverageContainer.begin(), _coverageContainer.end(), [&](const auto &coverage) {
			return coverage->coversRegion(region);
		});
	}

	bool CollisionSystem::View::_accept(const Proxy &proxy, const Filter &filter) const
	{
		if ((proxy.category & filter.categories) == 0 || (filter.ignoredCollider && *filter.ignoredCollider == proxy.key))
		{
			return false;
		}
		if (filter.sourceCollider)
		{
			const auto *source = _find(*filter.sourceCollider);
			if (source == nullptr || source->ownerGroup == proxy.ownerGroup || (source->category & proxy.mask) == 0 || (proxy.category & source->mask) == 0)
			{
				return false;
			}
		}
		switch (proxy.mode)
		{
		case Collider::Mode::Solid:
			return filter.solids;
		case Collider::Mode::Trigger:
			return filter.triggers;
		case Collider::Mode::QueryOnly:
			return filter.queryOnly;
		}
		return false;
	}

	CollisionSystem::RaycastResult CollisionSystem::View::_raycast(const Proxy &proxy, const Geometry::Ray &ray)
	{
		if (!proxy.pose)
		{
			return {Status::Indeterminate};
		}
		const auto &pose = *proxy.pose;
		const auto delta = ray.origin() - pose.center;
		const Vector localOrigin{delta.dot(pose.axis[0]) / pose.scale, delta.dot(pose.axis[1]) / pose.scale, delta.dot(pose.axis[2]) / pose.scale};
		const Vector localDirection{ray.direction().dot(pose.axis[0]), ray.direction().dot(pose.axis[1]), ray.direction().dot(pose.axis[2])};
		const double localDistance = ray.distance() / pose.scale;
		if (!finite(localOrigin) || !finite(localDirection) || !std::isfinite(localDistance))
		{
			return {Status::Indeterminate};
		}
		const Geometry::Ray localRay(localOrigin, localDirection, localDistance);
		Intersection result;
		std::optional<std::size_t> triangle;
		Status status = Status::Complete;

		const auto visitShape = [&](const auto &shape) {
			using Shape = std::decay_t<decltype(shape)>;
			if constexpr (std::is_same_v<Shape, Geometry::Sphere> || std::is_same_v<Shape, Geometry::AxisAlignedBox> || std::is_same_v<Shape, Geometry::Capsule>)
			{
				result = Geometry::RayIntersectionAlgorithm::intersect(localRay, shape);
			}
			else if constexpr (std::is_same_v<Shape, TriangleMesh>)
			{
				if (!proxy.meshIndex)
				{
					status = Status::Indeterminate;
					return;
				}
				const auto hit = proxy.meshIndex->raycast(localRay);
				result = hit.intersection;
				triangle = hit.triangle;
				if (!hit.complete)
				{
					status = Status::Indeterminate;
				}
			}
			else
			{
				status = Status::Unsupported;
				result = {IntersectionStatus::Miss};
			}
		};
		std::visit(visitShape, proxy.shape);

		if (result.status == IntersectionStatus::InvalidInput || result.status == IntersectionStatus::Indeterminate)
		{
			return {Status::Indeterminate};
		}
		if (result.status == IntersectionStatus::Miss)
		{
			return {status};
		}
		result.distance *= pose.scale;
		result.point = ray.pointAt(result.distance);
		if (!std::isfinite(result.distance) || !finite(result.point))
		{
			return {Status::Indeterminate};
		}
		if (result.normalValid)
		{
			result.normal = multiply(pose.axis[0], result.normal.x) + multiply(pose.axis[1], result.normal.y) + multiply(pose.axis[2], result.normal.z);
		}
		return {status, Hit{proxy.key, proxy.revision, result, triangle}};
	}

	CollisionSystem::RaycastResult CollisionSystem::View::raycast(const Geometry::Ray &ray, const Filter &filter) const
	{
		RaycastResult result;
		if (!_proxyContainer || (filter.sourceCollider && !_find(*filter.sourceCollider)))
		{
			return {Status::Indeterminate};
		}
		result.coverageComplete = _covers(ray);
		if (!result.coverageComplete)
		{
			result.status = Status::IncompleteCoverage;
		}
		const auto candidates = _candidates(ray);
		const auto count = candidates ? candidates->size() : _proxyContainer->size();
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto &proxy = (*_proxyContainer)[candidates ? (*candidates)[i] : i];
			if (!_accept(proxy, filter))
			{
				continue;
			}
			const auto candidate = _raycast(proxy, ray);
			result.status = combine(result.status, candidate.status);
			if (candidate.hit && (!result.hit || closer(*candidate.hit, *result.hit)))
			{
				result.hit = candidate.hit;
			}
		}
		return result;
	}

	CollisionSystem::RaycastResult CollisionSystem::View::raycast(const Geometry::Ray &ray) const
	{
		return raycast(ray, Filter{});
	}

	CollisionSystem::AllHits CollisionSystem::View::raycastAll(const Geometry::Ray &ray, const Filter &filter) const
	{
		AllHits result;
		if (!_proxyContainer || (filter.sourceCollider && !_find(*filter.sourceCollider)))
		{
			return {Status::Indeterminate};
		}
		result.coverageComplete = _covers(ray);
		if (!result.coverageComplete)
		{
			result.status = Status::IncompleteCoverage;
		}
		const auto candidates = _candidates(ray);
		const auto count = candidates ? candidates->size() : _proxyContainer->size();
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto &proxy = (*_proxyContainer)[candidates ? (*candidates)[i] : i];
			if (!_accept(proxy, filter))
			{
				continue;
			}
			const auto candidate = _raycast(proxy, ray);
			result.status = combine(result.status, candidate.status);
			if (candidate.hit)
			{
				result.hitContainer.push_back(*candidate.hit);
			}
		}
		std::sort(result.hitContainer.begin(), result.hitContainer.end(), closer);
		return result;
	}

	CollisionSystem::AllHits CollisionSystem::View::raycastAll(const Geometry::Ray &ray) const
	{
		return raycastAll(ray, Filter{});
	}
	CollisionSystem::RaycastResult CollisionSystem::View::raycastAny(const Geometry::Ray &ray, const Filter &filter) const
	{
		RaycastResult result;
		if (!_proxyContainer || (filter.sourceCollider && !_find(*filter.sourceCollider)))
		{
			return {Status::Indeterminate};
		}
		result.coverageComplete = _covers(ray);
		if (!result.coverageComplete)
		{
			result.status = Status::IncompleteCoverage;
		}
		const auto candidates = _candidates(ray);
		const auto count = candidates ? candidates->size() : _proxyContainer->size();
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto &proxy = (*_proxyContainer)[candidates ? (*candidates)[i] : i];
			if (!_accept(proxy, filter))
			{
				continue;
			}
			const auto candidate = _raycast(proxy, ray);
			if (candidate.hit)
			{
				// Existence does not require the hit to be the closest.
				return {result.coverageComplete ? Status::Complete : Status::IncompleteCoverage, candidate.hit, result.coverageComplete};
			}
			result.status = combine(result.status, candidate.status);
		}
		return result;
	}

	CollisionSystem::RaycastResult CollisionSystem::View::raycastAny(const Geometry::Ray &ray) const
	{
		return raycastAny(ray, Filter{});
	}

	CollisionSystem::VisibilityResult CollisionSystem::View::lineOfSight(const Geometry::Segment &segment, const Filter &filter) const
	{
		auto result = raycastAny(segment.ray(), filter);
		const auto visibility = result.hit ? Visibility::Blocked : (result.status == Status::Complete ? Visibility::Clear : Visibility::Unknown);
		return {visibility, std::move(result)};
	}

	CollisionSystem::VisibilityResult CollisionSystem::View::lineOfSight(const Geometry::Segment &segment) const
	{
		Filter filter;
		filter.triggers = false;
		filter.queryOnly = false;
		return lineOfSight(segment, filter);
	}

	const CollisionSystem::Proxy *CollisionSystem::View::_find(Key key) const
	{
		if (!_proxyContainer || key.world != _world)
		{
			return nullptr;
		}
		const auto compare = [](const Proxy &proxy, Key target) {
			return proxy.key < target;
		};
		const auto found = std::lower_bound(_proxyContainer->begin(), _proxyContainer->end(), key, compare);
		return found == _proxyContainer->end() || found->key != key ? nullptr : &*found;
	}

	std::optional<CollisionSystem::Region> CollisionSystem::View::_worldRegion(const Proxy &proxy)
	{
		if (!proxy.pose)
		{
			return std::nullopt;
		}
		const auto &pose = *proxy.pose;
		const auto worldPoint = [&](const Vector &point) {
			return pose.center + multiply(pose.axis[0], point.x * pose.scale) + multiply(pose.axis[1], point.y * pose.scale) + multiply(pose.axis[2], point.z * pose.scale);
		};
		const auto convert = [&](const auto &shape) -> std::optional<Region> {
			using Shape = std::decay_t<decltype(shape)>;
			if constexpr (std::is_same_v<Shape, Geometry::Sphere>)
			{
				return Region{Geometry::Sphere{worldPoint(shape.center), shape.radius * pose.scale}};
			}
			else if constexpr (std::is_same_v<Shape, Geometry::Capsule>)
			{
				return Region{Geometry::Capsule{{worldPoint(shape.spine.start), worldPoint(shape.spine.end)}, shape.radius * pose.scale}};
			}
			else if constexpr (std::is_same_v<Shape, Geometry::AxisAlignedBox>)
			{
				return Region{Geometry::OrientedBox{worldPoint(multiply(shape.minimum + shape.maximum, 0.5)), multiply(shape.maximum - shape.minimum, 0.5 * pose.scale), pose.axis}};
			}
			else
			{
				return std::nullopt;
			}
		};
		return std::visit(convert, proxy.shape);
	}

	Geometry::Contact CollisionSystem::View::_overlapMesh(const Region &region, const Proxy &mesh)
	{
		using ContactStatus = Geometry::Contact::Status;
		if (!mesh.pose || !mesh.meshIndex)
		{
			return {ContactStatus::Indeterminate};
		}
		const auto &pose = *mesh.pose;
		const auto localDirection = [&](const Vector &direction) {
			return Vector{direction.dot(pose.axis[0]), direction.dot(pose.axis[1]), direction.dot(pose.axis[2])};
		};
		const auto localPoint = [&](const Vector &point) {
			return multiply(localDirection(point - pose.center), 1.0 / pose.scale);
		};
		const auto toLocal = [&](const auto &shape) -> Region {
			using Shape = std::decay_t<decltype(shape)>;
			if constexpr (std::is_same_v<Shape, Geometry::Sphere>)
			{
				return Geometry::Sphere{localPoint(shape.center), shape.radius / pose.scale};
			}
			else if constexpr (std::is_same_v<Shape, Geometry::Capsule>)
			{
				return Geometry::Capsule{{localPoint(shape.spine.start), localPoint(shape.spine.end)}, shape.radius / pose.scale};
			}
			else
			{
				return Geometry::OrientedBox{localPoint(shape.center), multiply(shape.halfExtents, 1.0 / pose.scale), {localDirection(shape.axis[0]), localDirection(shape.axis[1]), localDirection(shape.axis[2])}};
			}
		};
		const auto local = std::visit(toLocal, region);
		const auto boundsOf = [](const auto &shape) {
			return Geometry::BoundsAlgorithm::bounds(shape);
		};
		const auto bounds = std::visit(boundsOf, local);
		if (!bounds)
		{
			return {ContactStatus::Indeterminate};
		}
		std::vector<std::size_t> triangleContainer;
		mesh.meshIndex->candidateTriangles(*bounds, triangleContainer);
		Geometry::Contact result{ContactStatus::Separated};
		bool complete = true;
		for (const auto index : triangleContainer)
		{
			const auto triangle = mesh.meshIndex->triangle(index);
			const auto query = [&](const auto &shape) {
				return Geometry::ContactAlgorithm::overlap(shape, triangle);
			};
			auto contact = std::visit(query, local);
			if (contact.status == ContactStatus::Indeterminate || contact.status == ContactStatus::InvalidInput)
			{
				complete = false;
				continue;
			}
			if (contact.overlaps() && (!result.overlaps() || (contact.status == ContactStatus::Penetrating && result.status == ContactStatus::Touching) || (contact.penetrationValid && (!result.penetrationValid || contact.penetration > result.penetration))))
			{
				result = contact;
				result.secondFeature = index;
			}
		}
		if (!result.overlaps())
		{
			return complete ? result : Geometry::Contact{ContactStatus::Indeterminate};
		}
		const auto worldDirection = [&](const Vector &direction) {
			return multiply(pose.axis[0], direction.x) + multiply(pose.axis[1], direction.y) + multiply(pose.axis[2], direction.z);
		};
		if (result.normalValid)
		{
			result.normal = worldDirection(result.normal);
		}
		if (result.witnessValid)
		{
			result.firstPoint = pose.center + multiply(worldDirection(result.firstPoint), pose.scale);
			result.secondPoint = pose.center + multiply(worldDirection(result.secondPoint), pose.scale);
			result.witnessValid = finite(result.firstPoint) && finite(result.secondPoint);
		}
		result.penetration *= pose.scale;
		if (!std::isfinite(result.penetration))
		{
			result.penetrationValid = false;
			complete = false;
		}
		result.complete = complete;
		return result;
	}

	Geometry::Contact CollisionSystem::View::overlap(Key first, Key second) const
	{
		using ContactStatus = Geometry::Contact::Status;
		const auto *a = _find(first);
		const auto *b = _find(second);
		if (a == nullptr || b == nullptr)
		{
			return {ContactStatus::InvalidInput};
		}
		if (a->ownerGroup == b->ownerGroup || (a->category & b->mask) == 0 || (b->category & a->mask) == 0 || a->mode == Collider::Mode::QueryOnly || b->mode == Collider::Mode::QueryOnly)
		{
			return {ContactStatus::Filtered};
		}
		if (!a->pose || !b->pose)
		{
			return {ContactStatus::Indeterminate};
		}
		const auto firstRegion = _worldRegion(*a);
		const auto secondRegion = _worldRegion(*b);
		if (firstRegion && b->meshIndex)
		{
			return _overlapMesh(*firstRegion, *b);
		}
		if (secondRegion && a->meshIndex)
		{
			return _overlapMesh(*secondRegion, *a).reversed();
		}
		if (!firstRegion || !secondRegion)
		{
			return {ContactStatus::Unsupported};
		}
		const auto query = [](const auto &firstShape, const auto &secondShape) {
			return Geometry::ContactAlgorithm::overlap(firstShape, secondShape);
		};
		return std::visit(query, *firstRegion, *secondRegion);
	}

	CollisionSystem::OverlapHits CollisionSystem::View::overlap(const Region &region, const Filter &filter) const
	{
		using ContactStatus = Geometry::Contact::Status;
		OverlapHits result;
		if (!_proxyContainer || (filter.sourceCollider && !_find(*filter.sourceCollider)))
		{
			return {Status::Indeterminate};
		}
		const auto boundsOf = [](const auto &shape) {
			return Geometry::BoundsAlgorithm::bounds(shape);
		};
		const auto bounds = std::visit(boundsOf, region);
		if (!bounds)
		{
			return {Status::Indeterminate};
		}
		result.coverageComplete = _covers(region);
		if (!result.coverageComplete)
		{
			result.status = Status::IncompleteCoverage;
		}
		const auto candidates = _candidates(*bounds);
		const auto count = candidates ? candidates->size() : _proxyContainer->size();
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto &proxy = (*_proxyContainer)[candidates ? (*candidates)[i] : i];
			if (!_accept(proxy, filter))
			{
				continue;
			}
			if (!proxy.pose)
			{
				result.status = combine(result.status, Status::Indeterminate);
				continue;
			}
			const auto target = _worldRegion(proxy);
			const auto query = [](const auto &firstShape, const auto &secondShape) {
				return Geometry::ContactAlgorithm::overlap(firstShape, secondShape);
			};
			const auto contact = target ? std::visit(query, region, *target) : _overlapMesh(region, proxy);
			if (!contact.complete)
			{
				result.status = combine(result.status, Status::Indeterminate);
			}
			if (contact.overlaps())
			{
				result.hitContainer.push_back({proxy.key, contact});
			}
			else if (contact.status == ContactStatus::Indeterminate || contact.status == ContactStatus::InvalidInput)
			{
				result.status = combine(result.status, Status::Indeterminate);
			}
		}
		return result;
	}

	CollisionSystem::OverlapHits CollisionSystem::View::overlap(const Region &region) const
	{
		return overlap(region, Filter{});
	}
	std::optional<CollisionSystem::Region> CollisionSystem::View::region(Key key) const
	{
		const auto *proxy = _find(key);
		return proxy == nullptr ? std::nullopt : _worldRegion(*proxy);
	}

	bool CollisionSystem::View::hasCoverageSources() const noexcept
	{
		return !_coverageContainer.empty();
	}

	bool CollisionSystem::View::certifiesExterior(const Geometry::Vector &point) const
	{
		if (!_proxyContainer || !finite(point))
		{
			return false;
		}
		return std::all_of(_coverageContainer.begin(), _coverageContainer.end(), [&](const auto &coverage) {
			return coverage->certifiesExterior(point);
		});
	}

	CollisionSystem::CastResult CollisionSystem::View::cast(const Geometry::MovingShape &moving, const Geometry::Vector &displacement, const Filter &filter) const
	{
		using CastStatus = Geometry::ShapeCast::Status;
		using Geometry::BoundsAlgorithm::bounds;
		if (!_proxyContainer || !finite(displacement) || (filter.sourceCollider && !_find(*filter.sourceCollider)))
		{
			return {};
		}
		const auto sweptBounds = [&](const Geometry::MovingShape &shape, const Vector &delta) -> std::optional<Geometry::AxisAlignedBox> {
			const auto boundsOf = [](const auto &value) {
				return bounds(value);
			};
			const auto start = std::visit(boundsOf, shape);
			const auto end = std::visit(boundsOf, Geometry::ShapeCastAlgorithm::translate(shape, delta));
			if (!start || !end)
			{
				return std::nullopt;
			}
			const auto &a = start->minimum;
			const auto &b = end->minimum;
			const auto &c = start->maximum;
			const auto &d = end->maximum;
			return Geometry::AxisAlignedBox{{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}, {std::max(c.x, d.x), std::max(c.y, d.y), std::max(c.z, d.z)}};
		};
		const auto swept = sweptBounds(moving, displacement);
		if (!swept)
		{
			return {};
		}
		const auto half = multiply(swept->maximum - swept->minimum, 0.5);
		const auto center = swept->minimum + half;
		if (!finite(half) || !finite(center))
		{
			return {};
		}
		if (!_covers(Region{Geometry::OrientedBox{center, half}}))
		{
			return {Status::IncompleteCoverage};
		}
		CastResult result{Status::Complete, 1.0, {}};
		const auto consider = [&](Key key, Geometry::ShapeCast candidate) {
			if (candidate.status == CastStatus::Miss)
			{
				return;
			}
			if (candidate.status == CastStatus::InvalidInput || candidate.status == CastStatus::Indeterminate)
			{
				result.status = Status::Indeterminate;
			}
			result.safeFraction = std::min(result.safeFraction, candidate.safeFraction);
			result.hitContainer.push_back({key, std::move(candidate)});
		};
		const auto candidates = _candidates(*swept);
		const auto count = candidates ? candidates->size() : _proxyContainer->size();
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto &proxy = (*_proxyContainer)[candidates ? (*candidates)[i] : i];
			if (!_accept(proxy, filter))
			{
				continue;
			}
			if (!proxy.pose)
			{
				consider(proxy.key, {});
				continue;
			}
			if (const auto target = _worldRegion(proxy))
			{
				const auto targetBoundsOf = [](const auto &shape) {
					return bounds(shape);
				};
				const auto targetBounds = std::visit(targetBoundsOf, *target);
				if (!targetBounds)
				{
					consider(proxy.key, {});
					continue;
				}
				if (targetBounds->maximum.x < swept->minimum.x || targetBounds->minimum.x > swept->maximum.x || targetBounds->maximum.y < swept->minimum.y || targetBounds->minimum.y > swept->maximum.y || targetBounds->maximum.z < swept->minimum.z || targetBounds->minimum.z > swept->maximum.z)
				{
					continue;
				}
				const auto toCastTarget = [](const auto &shape) -> Geometry::CastTarget {
					return shape;
				};
				const auto castTarget = std::visit(toCastTarget, *target);
				consider(proxy.key, Geometry::ShapeCastAlgorithm::cast(moving, displacement, castTarget));
				continue;
			}
			if (!proxy.meshIndex)
			{
				consider(proxy.key, {});
				continue;
			}
			const auto &pose = *proxy.pose;
			const auto localDirection = [&](const Vector &direction) {
				return Vector{direction.dot(pose.axis[0]), direction.dot(pose.axis[1]), direction.dot(pose.axis[2])};
			};
			const auto localPoint = [&](const Vector &point) {
				return multiply(localDirection(point - pose.center), 1.0 / pose.scale);
			};
			const auto toLocal = [&](const auto &shape) -> Geometry::MovingShape {
				using Shape = std::decay_t<decltype(shape)>;
				if constexpr (std::is_same_v<Shape, Geometry::Sphere>)
				{
					return Geometry::Sphere{localPoint(shape.center), shape.radius / pose.scale};
				}
				else
				{
					return Geometry::Capsule{{localPoint(shape.spine.start), localPoint(shape.spine.end)}, shape.radius / pose.scale};
				}
			};
			const auto local = std::visit(toLocal, moving);
			const auto delta = multiply(localDirection(displacement), 1.0 / pose.scale);
			const auto localBounds = sweptBounds(local, delta);
			if (!localBounds)
			{
				consider(proxy.key, {});
				continue;
			}
			std::vector<std::size_t> triangles;
			proxy.meshIndex->candidateTriangles(*localBounds, triangles);
			for (const auto triangle : triangles)
			{
				auto hit = Geometry::ShapeCastAlgorithm::cast(local, delta, proxy.meshIndex->triangle(triangle));
				if (hit.status == CastStatus::Miss)
				{
					continue;
				}
				const auto worldDirection = [&](const Vector &direction) {
					return multiply(pose.axis[0], direction.x) + multiply(pose.axis[1], direction.y) + multiply(pose.axis[2], direction.z);
				};
				auto &contact = hit.contact;
				contact.secondFeature = triangle;
				contact.normal = worldDirection(contact.normal);
				contact.firstPoint = pose.center + multiply(worldDirection(contact.firstPoint), pose.scale);
				contact.secondPoint = pose.center + multiply(worldDirection(contact.secondPoint), pose.scale);
				contact.penetration *= pose.scale;
				contact.separation *= pose.scale;
				consider(proxy.key, std::move(hit));
			}
		}
		std::sort(result.hitContainer.begin(), result.hitContainer.end(), [](const CastHit &a, const CastHit &b) {
			if (a.cast.safeFraction != b.cast.safeFraction)
			{
				return a.cast.safeFraction < b.cast.safeFraction;
			}
			if (a.collider != b.collider)
			{
				return a.collider < b.collider;
			}
			return a.cast.contact.secondFeature < b.cast.contact.secondFeature;
		});
		return result;
	}

	CollisionSystem::CastResult CollisionSystem::View::cast(const Geometry::MovingShape &moving, const Geometry::Vector &displacement) const
	{
		Filter filter;
		filter.triggers = false;
		filter.queryOnly = false;
		return cast(moving, displacement, filter);
	}
}
