#pragma once

#include <array>
#include <atomic>
#include <compare>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "collision/collider.hpp"
#include "engine/system.hpp"
#include "geometry/contact.hpp"
#include "geometry/shape_cast.hpp"
#include "geometry/triangle_mesh_index.hpp"

namespace spk
{
	class CollisionSystem final : public System
	{
	public:
		struct Key
		{
			std::uint64_t world = 0;
			std::uint64_t serial = 0;
			auto operator<=>(const Key &) const = default;
		};

		enum class IndexPolicy
		{
			Automatic,
			Linear,
			Indexed
		};

		struct Filter
		{
			std::uint32_t categories = 0xffffffffu;
			bool solids = true;
			bool triggers = true;
			bool queryOnly = true;
			std::optional<Key> ignoredCollider;
			std::optional<Key> sourceCollider; // Applies both pair masks and excludes its owner.
		};

		struct Hit
		{
			Key collider;
			std::uint64_t revision;
			Geometry::RayIntersection intersection;
			std::optional<std::size_t> triangle;
		};

		enum class Status
		{
			Complete,
			IncompleteCoverage,
			Unsupported,
			Indeterminate
		};

		struct RaycastResult
		{
			Status status = Status::Complete;
			std::optional<Hit> hit;
			bool coverageComplete = true;
		};

		enum class Visibility
		{
			Clear,
			Blocked,
			Unknown
		};

		struct VisibilityResult
		{
			Visibility visibility = Visibility::Unknown;
			RaycastResult query;
		};

		using Region = std::variant<Geometry::Sphere, Geometry::Capsule, Geometry::OrientedBox>;

		class Coverage
		{
		public:
			virtual ~Coverage() = default;
			[[nodiscard]] virtual bool coversRay(const Geometry::Ray &ray) const = 0;
			[[nodiscard]] virtual bool coversRegion(const Region &region) const = 0;
			[[nodiscard]] virtual bool certifiesExterior(const Geometry::Vector &) const
			{
				return false;
			}
		};

		// Owner-thread source; nullptr means not bound. Snapshots must not
		// retain live mutable ECS or chunk pointers.
		class CoverageSource : public System,
							   public Registry<CoverageSource, EngineHeadless *>::Object
		{
		protected:
			explicit CoverageSource(const std::string &name) :
				System(name)
			{
			}

		public:
			~CoverageSource() override = default;
			[[nodiscard]] virtual std::shared_ptr<const Coverage> captureCoverage() const = 0;
		};

		struct CastHit
		{
			Key collider;
			Geometry::ShapeCast cast;
		};

		struct CastResult
		{
			Status status = Status::Indeterminate;
			double safeFraction = 0.0;
			std::vector<CastHit> hitContainer;
		};

		struct OverlapHit
		{
			Key collider;
			Geometry::Contact contact;
		};

		struct OverlapHits
		{
			Status status = Status::Complete;
			std::vector<OverlapHit> hitContainer;
			bool coverageComplete = true;
		};

		struct AllHits
		{
			Status status = Status::Complete;
			std::vector<Hit> hitContainer;
			bool coverageComplete = true;
		};

	private:
		struct Pose
		{
			Geometry::Vector center;
			std::array<Geometry::Vector, 3> axis;
			double scale = 1.0;
		};

		struct Proxy
		{
			Key key;
			std::uint64_t revision;
			std::uint32_t category;
			std::uint32_t mask;
			std::uint64_t ownerGroup;
			Collider::Mode mode;
			std::optional<Pose> pose;
			Collider::Shape shape;
			std::shared_ptr<const Geometry::TriangleMeshIndex> meshIndex;
		};

		class SceneIndex;

	public:
		// Copies of a view retain immutable proxy and mesh data. No live ECS
		// pointers are read during a query, including on worker threads.
		class View
		{
		private:
			friend class CollisionSystem;
			std::shared_ptr<const std::vector<Proxy>> _proxyContainer;
			std::shared_ptr<const SceneIndex> _sceneIndex;
			std::vector<std::shared_ptr<const Coverage>> _coverageContainer;
			std::uint64_t _world = 0;
			std::uint64_t _stamp = 0;
			std::size_t _meshCookCount = 0;

			[[nodiscard]] bool _accept(const Proxy &proxy, const Filter &filter) const;
			[[nodiscard]] static RaycastResult _raycast(const Proxy &proxy, const Geometry::Ray &ray);
			[[nodiscard]] static std::optional<Region> _worldRegion(const Proxy &proxy);
			[[nodiscard]] static std::optional<Geometry::AxisAlignedBox> _proxyBounds(const Proxy &proxy);
			[[nodiscard]] std::optional<std::vector<std::size_t>> _candidates(const Geometry::Ray &ray) const;
			[[nodiscard]] std::optional<std::vector<std::size_t>> _candidates(const Geometry::AxisAlignedBox &bounds) const;
			[[nodiscard]] static Geometry::Contact _overlapMesh(const Region &region, const Proxy &mesh);
			[[nodiscard]] const Proxy *_find(Key key) const;
			[[nodiscard]] bool _covers(const Geometry::Ray &ray) const;
			[[nodiscard]] bool _covers(const Region &region) const;

		public:
			[[nodiscard]] std::uint64_t stamp() const noexcept;
			[[nodiscard]] std::uint64_t world() const noexcept;
			[[nodiscard]] std::size_t size() const noexcept;
			[[nodiscard]] std::size_t meshCookCount() const noexcept;
			[[nodiscard]] bool indexed() const noexcept;
			[[nodiscard]] std::size_t sceneIndexBytes() const noexcept;
			[[nodiscard]] RaycastResult raycast(const Geometry::Ray &ray, const Filter &filter) const;
			[[nodiscard]] RaycastResult raycast(const Geometry::Ray &ray) const;
			[[nodiscard]] AllHits raycastAll(const Geometry::Ray &ray, const Filter &filter) const;
			[[nodiscard]] AllHits raycastAll(const Geometry::Ray &ray) const;
			// A confirmed hit certifies existence even when other candidates are unresolved.
			[[nodiscard]] RaycastResult raycastAny(const Geometry::Ray &ray, const Filter &filter) const;
			[[nodiscard]] RaycastResult raycastAny(const Geometry::Ray &ray) const;
			// Closed segment; exclude endpoint colliders explicitly with the filter.
			// A known obstruction is conclusive even if coverage is incomplete.
			[[nodiscard]] VisibilityResult lineOfSight(const Geometry::Segment &segment, const Filter &filter) const;
			[[nodiscard]] VisibilityResult lineOfSight(const Geometry::Segment &segment) const;
			[[nodiscard]] Geometry::Contact overlap(Key first, Key second) const;
			[[nodiscard]] OverlapHits overlap(const Region &region, const Filter &filter) const;
			[[nodiscard]] OverlapHits overlap(const Region &region) const;
			[[nodiscard]] CastResult cast(const Geometry::MovingShape &moving, const Geometry::Vector &displacement, const Filter &filter) const;
			[[nodiscard]] CastResult cast(const Geometry::MovingShape &moving, const Geometry::Vector &displacement) const;
			[[nodiscard]] std::optional<Region> region(Key key) const;
			[[nodiscard]] bool hasCoverageSources() const noexcept;
			[[nodiscard]] bool certifiesExterior(const Geometry::Vector &point) const;
		};

	private:
		using ColliderRegistry = Registry<Collider, EngineHeadless *>;
		inline static std::atomic_uint64_t _nextWorld{1};
		std::uint64_t _world = 0;
		std::uint64_t _nextSerial = 1;
		std::uint64_t _stamp = 0;
		std::unordered_map<Collider *, Key> _keyCollection;
		std::unordered_map<std::uint64_t, std::shared_ptr<const Geometry::TriangleMeshIndex>> _meshIndexCollection;
		ColliderRegistry::OnEditionContract _removalContract;

		[[nodiscard]] static std::optional<Pose> _capturePose(const Collider &collider);

	public:
		CollisionSystem();
		void attach(EngineHeadless *engine) override;

		// Capture and resolve are owner-thread operations. Capture is explicit:
		// callers choose the barrier relative to world edits and motion.
		[[nodiscard]] View capture(IndexPolicy policy = IndexPolicy::Automatic);
		[[nodiscard]] Collider *resolve(Key key) const noexcept;
		[[nodiscard]] std::optional<Key> key(const Collider &collider) const noexcept;
		[[nodiscard]] RaycastResult raycast(const Geometry::Ray &ray);
	};
}
