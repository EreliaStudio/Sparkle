#include "mesh_contact.hpp"

#include "collision/constants.hpp"
#include "convex_contact.hpp"
#include "geometry/mesh_bvh.hpp"
#include "primitive_bounds.hpp"
#include "shape_cast_algorithm.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace spk::MeshContact
{
	namespace
	{
		using D = ConvexContact::D;
		using ConvexContact::times;
		using Tree = Geometry::MeshBVH;
		using Bounds = Geometry::AxisAlignedBox;
		using Triangle = std::array<D, 3>;

		D transform(const Matrix4x4 &m, const D &p)
		{
			return {
				m[0][0] * p.x + m[1][0] * p.y + m[2][0] * p.z + m[3][0],
				m[0][1] * p.x + m[1][1] * p.y + m[2][1] * p.z + m[3][1],
				m[0][2] * p.x + m[1][2] * p.y + m[2][2] * p.z + m[3][2]};
		}

		Bounds triangleBounds(const Triangle &triangle)
		{
			const auto extent = [&](std::size_t axis, bool upper) {
				const double a = triangle[0].data[axis], b = triangle[1].data[axis], c = triangle[2].data[axis];
				return PrimitiveBounds::outward(upper ? (std::max)({a, b, c}) : (std::min)({a, b, c}), upper);
			};
			return {{extent(0, false), extent(1, false), extent(2, false)}, {extent(0, true), extent(1, true), extent(2, true)}};
		}

		double pointSegmentSquared(const D &p, const D &a, const D &b)
		{
			const D u = b - a;
			const double length = u.dot(u);
			const D difference = p - a - times(u, length == 0 ? 0 : std::clamp((p - a).dot(u) / length, 0.0, 1.0));
			return difference.dot(difference);
		}

		bool inside(const D &p, const Triangle &triangle, const D &normal)
		{
			for (std::size_t i = 0; i < 3; ++i)
			{
				if ((triangle[(i + 1) % 3] - triangle[i]).cross(p - triangle[i]).dot(normal) < 0)
				{
					return false;
				}
			}
			return true;
		}

		double pointTriangleSquared(const D &p, const Triangle &triangle)
		{
			const D normal = (triangle[1] - triangle[0]).cross(triangle[2] - triangle[0]);
			const double length = normal.dot(normal);
			if (length > 0)
			{
				const double distance = (p - triangle[0]).dot(normal);
				if (inside(p - times(normal, distance / length), triangle, normal))
				{
					return distance * distance / length;
				}
			}
			return (std::min)({pointSegmentSquared(p, triangle[0], triangle[1]), pointSegmentSquared(p, triangle[1], triangle[2]), pointSegmentSquared(p, triangle[2], triangle[0])});
		}

		double segmentSegmentSquared(const D &a, const D &b, const D &c, const D &d)
		{
			const D u = b - a, v = d - c, w = a - c;
			const D normal = u.cross(v);
			const double denominator = normal.dot(normal);
			double result = (std::min)({pointSegmentSquared(a, c, d), pointSegmentSquared(b, c, d), pointSegmentSquared(c, a, b), pointSegmentSquared(d, a, b)});
			if (denominator > 0)
			{
				const double s = v.cross(w).dot(normal) / denominator;
				const double t = u.cross(w).dot(normal) / denominator;
				if (s >= 0 && s <= 1 && t >= 0 && t <= 1)
				{
					const D difference = w + times(u, s) - times(v, t);
					result = (std::min)(result, difference.dot(difference));
				}
			}
			return result;
		}

		double segmentTriangleSquared(const D &a, const D &b, const Triangle &triangle)
		{
			const D normal = (triangle[1] - triangle[0]).cross(triangle[2] - triangle[0]);
			const double da = (a - triangle[0]).dot(normal), db = (b - triangle[0]).dot(normal);
			if (((da <= 0 && db >= 0) || (da >= 0 && db <= 0)) && da != db)
			{
				if (inside(a + times(b - a, da / (da - db)), triangle, normal))
				{
					return 0;
				}
			}
			double result = (std::min)(pointTriangleSquared(a, triangle), pointTriangleSquared(b, triangle));
			for (std::size_t i = 0; i < 3; ++i)
			{
				result = (std::min)(result, segmentSegmentSquared(a, b, triangle[i], triangle[(i + 1) % 3]));
			}
			return result;
		}

		bool trianglesIntersect(const Triangle &a, const Triangle &b)
		{
			double scale = 0;
			for (std::size_t i = 0; i < 3; ++i)
			{
				scale = (std::max)({scale, (a[i] - a[(i + 1) % 3]).length(), (b[i] - b[(i + 1) % 3]).length()});
			}
			const double tolerance = ::spk::Collision::Constants::TriangleIntersectionRelativeTolerance * scale;
			for (std::size_t i = 0; i < 3; ++i)
			{
				if (segmentTriangleSquared(a[i], a[(i + 1) % 3], b) <= tolerance * tolerance ||
					segmentTriangleSquared(b[i], b[(i + 1) % 3], a) <= tolerance * tolerance)
				{
					return true;
				}
			}
			return false;
		}

	}

	Geometry::AxisAlignedBox worldBounds(const Geometry::AxisAlignedBox &box, const Matrix4x4 &matrix)
	{
		// Translation-only meshes (including ordinary voxel chunks) do not
		// need nine products and interval selections for every BVH node.
		const bool unitDiagonal = matrix[0][0] == 1 && matrix[1][1] == 1 && matrix[2][2] == 1;
		const bool zeroOffDiagonal = matrix[0][1] == 0 && matrix[0][2] == 0 && matrix[1][0] == 0 && matrix[1][2] == 0 && matrix[2][0] == 0 && matrix[2][1] == 0;
		if (unitDiagonal && zeroOffDiagonal)
		{
			const auto translate = [&](const Vector3 &point, bool upper) {
				const auto x = PrimitiveBounds::outward(static_cast<double>(point.x) + matrix[3][0], upper);
				const auto y = PrimitiveBounds::outward(static_cast<double>(point.y) + matrix[3][1], upper);
				const auto z = PrimitiveBounds::outward(static_cast<double>(point.z) + matrix[3][2], upper);
				return Vector3{x, y, z};
			};
			return {translate(box.minimum, false), translate(box.maximum, true)};
		}
		// Interval evaluation of the affine image: no inverse and no float midpoint/extent overflow.
		const auto extent = [&](std::size_t row, bool upper) {
			double value = matrix[3][row];
			for (std::size_t column = 0; column < 3; ++column)
			{
				const double coefficient = matrix[column][row];
				const double a = coefficient * box.minimum.data[column], b = coefficient * box.maximum.data[column];
				value += upper ? (std::max)(a, b) : (std::min)(a, b);
			}
			return PrimitiveBounds::outward(value, upper);
		};
		return {{extent(0, false), extent(1, false), extent(2, false)}, {extent(0, true), extent(1, true), extent(2, true)}};
	}

	// Internal access to the existing immutable tree. A small mesh is treated as one leaf.
	struct Traversal
	{
		static Geometry::Mesh prepare(Geometry::Mesh mesh)
		{
			if (mesh.indexCount() == 0 || mesh._collisionIndex)
			{
				return mesh;
			}
			const std::lock_guard lock(mesh._bounds->collisionMutex);
			auto index = mesh._bounds->collisionIndex.lock();
			if (!index)
			{
				Tree::Builder builder;
				builder.setMesh(mesh);
				index = std::make_shared<const Tree>(std::move(builder).build());
				mesh._bounds->collisionIndex = index;
			}
			mesh._collisionIndex = std::move(index);
			return mesh;
		}

		static Geometry::Mesh prepare(Tree index)
		{
			if (index.triangleCount() == 0)
			{
				return {};
			}
			auto mesh = index.mesh();
			mesh._collisionIndex = std::make_shared<const Tree>(std::move(index));
			return mesh;
		}

		static const Tree &index(const Geometry::Mesh &mesh)
		{
			return *mesh._collisionIndex;
		}

		static bool branch(const Tree &tree, std::size_t index)
		{
			return !tree._data->nodes.empty() && tree._data->nodes[index].count == 0;
		}

		static Bounds bounds(const Tree &tree, std::size_t index, const Matrix4x4 &matrix)
		{
			return worldBounds(tree._data->nodes.empty() ? tree.boundingBox() : tree._data->nodes[index].bounds, matrix);
		}

		template <typename TVisitor>
		static bool visitIndexedLeaf(const Tree &tree, std::size_t index, const Matrix4x4 &matrix, TVisitor &&visitor)
		{
			const auto &data = *tree._data;
			const bool direct = data.nodes.empty();
			const std::size_t first = direct ? 0 : data.nodes[index].first;
			const std::size_t count = direct ? tree.triangleCount() : data.nodes[index].count;
			const auto vertices = data.mesh.vertices();
			const auto indices = data.mesh.indices();
			const bool translationOnly = matrix[0][0] == 1 && matrix[1][1] == 1 && matrix[2][2] == 1 && matrix[0][1] == 0 && matrix[0][2] == 0 && matrix[1][0] == 0 && matrix[1][2] == 0 && matrix[2][0] == 0 && matrix[2][1] == 0;
			const D offset{matrix[3][0], matrix[3][1], matrix[3][2]};
			for (std::size_t i = first; i < first + count; ++i)
			{
				const auto triangleId = direct ? i : data.order[i];
				const auto triangleIndex = 3 * triangleId;
				const D a(vertices[indices[triangleIndex]]), b(vertices[indices[triangleIndex + 1]]), c(vertices[indices[triangleIndex + 2]]);
				const auto normal = (b - a).cross(c - a);
				if (normal.dot(normal) == 0)
				{
					continue;
				}
				const Triangle triangle = translationOnly ? Triangle{a + offset, b + offset, c + offset} : Triangle{transform(matrix, a), transform(matrix, b), transform(matrix, c)};
				if (visitor(triangle, triangleId))
				{
					return true;
				}
			}
			return false;
		}

		template <typename TVisitor>
		static bool visitLeaf(const Tree &tree, std::size_t index, const Matrix4x4 &matrix, TVisitor &&visitor)
		{
			return visitIndexedLeaf(tree, index, matrix, [&](const Triangle &triangle, std::size_t) {
				return visitor(triangle);
			});
		}

		// A cached index is only a hint: validate the current geometry and
		// transformation, including when a collider has been rebound.
		static std::optional<Triangle> worldTriangle(const Tree &tree, std::size_t index, const Matrix4x4 &matrix)
		{
			if (index >= tree.triangleCount())
			{
				return std::nullopt;
			}
			const auto triangle = tree.triangle(index);
			const D a(triangle[0]), b(triangle[1]), c(triangle[2]);
			const auto normal = (b - a).cross(c - a);
			if (normal.dot(normal) == 0)
			{
				return std::nullopt;
			}
			return Triangle{transform(matrix, a), transform(matrix, b), transform(matrix, c)};
		}

		template <typename TVisitor>
		static bool query(const Tree &tree, std::size_t index, const Matrix4x4 &matrix, const Bounds &target, TVisitor &visitor)
		{
			if (!bounds(tree, index, matrix).overlaps(target))
			{
				return false;
			}
			if (branch(tree, index))
			{
				return query(tree, index + 1, matrix, target, visitor) || query(tree, tree._data->nodes[index].first, matrix, target, visitor);
			}
			return visitLeaf(tree, index, matrix, [&](const Triangle &triangle) {
				return triangleBounds(triangle).overlaps(target) && visitor(triangle);
			});
		}

		static void raycast(const Tree &tree, std::size_t node, const Matrix4x4 &matrix, const Geometry::Ray &ray, std::optional<RayHit> &best)
		{
			const double limit = best ? best->distance : ray.length();
			if (!ray.intersect(bounds(tree, node, matrix), limit))
			{
				return;
			}
			if (branch(tree, node))
			{
				raycast(tree, node + 1, matrix, ray, best);
				raycast(tree, tree._data->nodes[node].first, matrix, ray, best);
				return;
			}
			visitLeaf(tree, node, matrix, [&](const Triangle &triangle) {
				const D normal = (triangle[1] - triangle[0]).cross(triangle[2] - triangle[0]);
				const double magnitude = normal.length();
				if (magnitude == 0)
				{
					return false;
				}
				const D origin(ray.origin());
				const D direction = ray.direction();
				const double denominator = normal.dot(direction);
				const double offset = normal.dot(triangle[0] - origin);
				double distance = 0;
				if (denominator != 0)
				{
					distance = offset / denominator;
					if (!inside(origin + times(direction, distance), triangle, normal))
					{
						return false;
					}
				}
				else
				{
					if (offset != 0)
					{
						return false;
					}
					double exit = best ? best->distance : ray.length();
					for (std::size_t i = 0; i < 3; ++i)
					{
						const D edge = triangle[(i + 1) % 3] - triangle[i];
						const double a = edge.cross(origin - triangle[i]).dot(normal);
						const double b = edge.cross(direction).dot(normal);
						if (b == 0)
						{
							if (a < 0)
							{
								return false;
							}
						}
						else if (b > 0)
						{
							distance = (std::max)(distance, -a / b);
						}
						else
						{
							exit = (std::min)(exit, -a / b);
						}
					}
					if (distance > exit)
					{
						return false;
					}
				}
				if (distance >= 0 && distance <= ray.length() && (!best || distance < best->distance))
				{
					best = RayHit{distance, Vector3(times(normal, (denominator > 0 ? -1.0 : 1.0) / magnitude))};
				}
				return false;
			});
		}

		struct BoundedTriangle
		{
			Triangle triangle;
			Bounds bounds;
			std::size_t index;
		};

		// Cache target triangles within each leaf pair. A leaf may be visited
		// repeatedly by the source triangles; decode and transform it once.
		// Expert-created larger leaves retain the allocation-free fallback.
		template <typename SourceBounds, typename Visitor>
		static bool leafPair(const Tree &a, std::size_t ia, const Matrix4x4 &ma, const Tree &b, std::size_t ib, const Matrix4x4 &mb, const Bounds &bb, SourceBounds &&sourceBounds, Visitor &visitor)
		{
			const auto count = b._data->nodes.empty() ? b.triangleCount() : b._data->nodes[ib].count;
			std::array<BoundedTriangle, Geometry::Constants::MeshBVHDirectThreshold> cached;
			std::size_t cachedCount = 0;
			bool collected = false;
			return visitIndexedLeaf(a, ia, ma, [&](const Triangle &ta, std::size_t indexA) {
				const auto box = sourceBounds(ta);
				if (!box.overlaps(bb))
				{
					return false;
				}
				if (count > cached.size())
				{
					return visitIndexedLeaf(b, ib, mb, [&](const Triangle &tb, std::size_t indexB) {
						return box.overlaps(triangleBounds(tb)) && visitor(ta, tb, indexA, indexB);
					});
				}
				if (!collected)
				{
					const bool hit = visitIndexedLeaf(b, ib, mb, [&](const Triangle &tb, std::size_t indexB) {
						const auto targetBounds = triangleBounds(tb);
						cached[cachedCount++] = {tb, targetBounds, indexB};
						return box.overlaps(targetBounds) && visitor(ta, tb, indexA, indexB);
					});
					collected = true;
					return hit;
				}
				for (std::size_t i = 0; i < cachedCount; ++i)
				{
					if (box.overlaps(cached[i].bounds) && visitor(ta, cached[i].triangle, indexA, cached[i].index))
					{
						return true;
					}
				}
				return false;
			});
		}

		// Carry the unsplit node's world bounds through recursion rather than
		// transforming the same node again for each child on the other side.
		template <typename SourceBounds, typename Visitor>
		static bool traversePair(const Tree &a, std::size_t ia, const Matrix4x4 &ma, const Bounds &ba, const Tree &b, std::size_t ib, const Matrix4x4 &mb, const Bounds &bb, SourceBounds &sourceBounds, Visitor &visitor)
		{
			if (!ba.overlaps(bb))
			{
				return false;
			}
			const bool splitA = branch(a, ia), splitB = branch(b, ib);
			if (splitA && (!splitB || ba.surfaceArea() >= bb.surfaceArea()))
			{
				const auto left = ia + 1;
				const auto right = a._data->nodes[ia].first;
				return traversePair(a, left, ma, sourceBounds(bounds(a, left, ma)), b, ib, mb, bb, sourceBounds, visitor) || traversePair(a, right, ma, sourceBounds(bounds(a, right, ma)), b, ib, mb, bb, sourceBounds, visitor);
			}
			if (splitB)
			{
				const auto left = ib + 1;
				const auto right = b._data->nodes[ib].first;
				return traversePair(a, ia, ma, ba, b, left, mb, bounds(b, left, mb), sourceBounds, visitor) || traversePair(a, ia, ma, ba, b, right, mb, bounds(b, right, mb), sourceBounds, visitor);
			}
			const auto triangleSourceBounds = [&](const Triangle &triangle) {
				return sourceBounds(triangleBounds(triangle));
			};
			return leafPair(a, ia, ma, b, ib, mb, bb, triangleSourceBounds, visitor);
		}

		template <typename Visitor>
		static bool sweepPair(const Tree &a, std::size_t ia, const Matrix4x4 &ma, const Tree &b, std::size_t ib, const Matrix4x4 &mb, const D &motion, Visitor &visitor)
		{
			const auto sourceBounds = [&](const Bounds &box) {
				return ShapeCasting::sweptBounds(box, motion);
			};
			const auto indexedVisitor = [&](const Triangle &ta, const Triangle &tb, std::size_t, std::size_t) {
				return visitor(ta, tb);
			};
			return traversePair(a, ia, ma, sourceBounds(bounds(a, ia, ma)), b, ib, mb, bounds(b, ib, mb), sourceBounds, indexedVisitor);
		}

		static bool pair(const Tree &a, std::size_t ia, const Matrix4x4 &ma, const Tree &b, std::size_t ib, const Matrix4x4 &mb, std::optional<std::pair<std::size_t, std::size_t>> *hint)
		{
			if (hint != nullptr && *hint)
			{
				const auto ta = worldTriangle(a, (*hint)->first, ma);
				const auto tb = worldTriangle(b, (*hint)->second, mb);
				if (ta && tb && triangleBounds(*ta).overlaps(triangleBounds(*tb)) && trianglesIntersect(*ta, *tb))
				{
					return true;
				}
				hint->reset();
			}
			const auto sourceBounds = [](const Bounds &box) {
				return box;
			};
			const auto visitor = [&](const Triangle &ta, const Triangle &tb, std::size_t indexA, std::size_t indexB) {
				if (!trianglesIntersect(ta, tb))
				{
					return false;
				}
				if (hint != nullptr)
				{
					*hint = std::pair{indexA, indexB};
				}
				return true;
			};
			return traversePair(a, ia, ma, bounds(a, ia, ma), b, ib, mb, bounds(b, ib, mb), sourceBounds, visitor);
		}
	};

	std::optional<RayHit> raycast(const Geometry::Mesh &mesh, const Matrix4x4 &matrix, const Geometry::Ray &ray)
	{
		std::optional<RayHit> result;
		if (mesh.indexCount() != 0)
		{
			const auto prepared = Traversal::prepare(mesh);
			Traversal::raycast(Traversal::index(prepared), 0, matrix, ray, result);
		}
		return result;
	}

	Geometry::Mesh prepare(Geometry::Mesh mesh)
	{
		return Traversal::prepare(std::move(mesh));
	}

	Geometry::Mesh prepare(Geometry::MeshBVH mesh)
	{
		return Traversal::prepare(std::move(mesh));
	}

	bool intersects(const Geometry::Mesh &a, const Matrix4x4 &ma, const Bounds &ba, const Geometry::Mesh &b, const Matrix4x4 &mb, const Bounds &bb, std::optional<std::pair<std::size_t, std::size_t>> *hint)
	{
		if (a.indexCount() == 0 || b.indexCount() == 0 || !ba.overlaps(bb))
		{
			return false;
		}
		const auto first = Traversal::prepare(a);
		const auto second = Traversal::prepare(b);
		return Traversal::pair(Traversal::index(first), 0, ma, Traversal::index(second), 0, mb, hint);
	}

}

namespace spk::ShapeCasting
{
	namespace
	{
		void validateTransform(const Matrix4x4 &matrix)
		{
			for (std::size_t column = 0; column < 4; ++column)
			{
				for (std::size_t row = 0; row < 4; ++row)
				{
					if (!std::isfinite(matrix[column][row]))
					{
						throw std::invalid_argument("Shape casting requires finite affine transforms");
					}
				}
			}
			if (matrix[0][3] != 0 || matrix[1][3] != 0 || matrix[2][3] != 0 || matrix[3][3] != 1)
			{
				throw std::invalid_argument("Shape casting requires affine transforms");
			}
		}

		auto triangleSupport(const std::array<Point, 3> &triangle)
		{
			return [&](const Point &direction) {
				const auto compare = [&](const Point &a, const Point &b) {
					return a.dot(direction) < b.dot(direction);
				};
				return *std::max_element(triangle.begin(), triangle.end(), compare);
			};
		}

		// Continuous SAT: the overlap of all projected time intervals is
		// the intersection interval for translating nondegenerate triangles.
		Result triangleCast(const std::array<Point, 3> &a, const std::array<Point, 3> &b, const Point &motion, double earlierThan)
		{
			using ConvexContact::times;
			const std::array<Point, 3> ea{a[1] - a[0], a[2] - a[1], a[0] - a[2]};
			const std::array<Point, 3> eb{b[1] - b[0], b[2] - b[1], b[0] - b[2]};
			const Point na = ea[0].cross(ea[1]), nb = eb[0].cross(eb[1]);
			if (na.length() == 0 || nb.length() == 0)
			{
				return convexCast(triangleSupport(a), triangleSupport(b), motion);
			}
			double entry = 0, exit = 1;
			std::optional<Point> normal;
			const auto clip = [&](const Point &axis) {
				// Interval clipping is invariant under positive scaling of the axis.
				// Normalize only the final blocking normal, not every candidate.
				if (axis.dot(axis) == 0)
				{
					return true;
				}
				const auto aminmax = std::minmax({a[0].dot(axis), a[1].dot(axis), a[2].dot(axis)});
				const auto bminmax = std::minmax({b[0].dot(axis), b[1].dot(axis), b[2].dot(axis)});
				const double velocity = motion.dot(axis);
				if (velocity == 0)
				{
					return aminmax.second >= bminmax.first && bminmax.second >= aminmax.first;
				}
				double first = (bminmax.first - aminmax.second) / velocity;
				double last = (bminmax.second - aminmax.first) / velocity;
				if (first > last)
				{
					std::swap(first, last);
				}
				if (first > entry)
				{
					entry = first;
					normal = velocity > 0 ? -axis : axis;
				}
				exit = (std::min)(exit, last);
				return entry <= exit && entry < earlierThan;
			};
			if (!clip(na) || !clip(nb))
			{
				return {};
			}
			for (const auto &x : ea)
			{
				if (!clip(na.cross(x)))
				{
					return {};
				}
				for (const auto &y : eb)
				{
					if (!clip(x.cross(y)))
					{
						return {};
					}
				}
			}
			for (const auto &y : eb)
			{
				if (!clip(nb.cross(y)))
				{
					return {};
				}
			}
			// The caller already has a verified earlier or equal impact. In
			// this case computing another GJK witness cannot improve the hit.
			if (entry >= earlierThan)
			{
				return {};
			}
			const Point translation = times(motion, entry);
			const auto distance = convexDistance(triangleSupport(a), triangleSupport(b), translation);
			if (!std::isfinite(distance.upper) || distance.upper > ContactTolerance)
			{
				return Result{.status = Status::NonConvergent};
			}
			Result result;
			result.status = entry == 0 ? Status::InitialContact : Status::Impact;
			result.time = entry;
			result.distance = motion.length() * entry;
			result.translation = translation;
			if (normal)
			{
				result.normal = times(*normal, 1 / normal->length());
			}
			result.witness = distance.witness;
			return result;
		}

		Result meshMesh(const Geometry::Mesh &a, const Matrix4x4 &ma, const Geometry::Mesh &b, const Matrix4x4 &mb, const Point &motion)
		{
			if (a.empty() || b.empty())
			{
				return {};
			}
			const auto first = MeshContact::prepare(a), second = MeshContact::prepare(b);
			Result best;
			bool unresolved = false;
			auto visitor = [&](const std::array<Point, 3> &ta, const std::array<Point, 3> &tb) {
				const auto hit = triangleCast(ta, tb, motion, best.hit() ? best.time : std::numeric_limits<double>::infinity());
				unresolved |= hit.status == Status::NonConvergent;
				if (hit.hit() && (!best.hit() || hit.time < best.time))
				{
					best = hit;
				}
				return best.hit() && best.time == 0;
			};
			MeshContact::Traversal::sweepPair(MeshContact::Traversal::index(first), 0, ma, MeshContact::Traversal::index(second), 0, mb, motion, visitor);
			if (unresolved && (!best.hit() || best.time > 0))
			{
				return Result{.status = Status::NonConvergent};
			}
			return best;
		}

	}

	Geometry::AxisAlignedBox bounds(const Geometry::Mesh &mesh, const Matrix4x4 &matrix)
	{
		validateTransform(matrix);
		return MeshContact::worldBounds(mesh.bounds(), matrix);
	}

	Geometry::AxisAlignedBox sweptBounds(const Geometry::AxisAlignedBox &initial, const Point &displacement)
	{
		if (!initial.isValid() || !std::isfinite(displacement.length()))
		{
			throw std::invalid_argument("Shape cast requires valid bounds and finite displacement");
		}
		Geometry::AxisAlignedBox result;
		for (std::size_t i = 0; i < 3; ++i)
		{
			result.minimum.data[i] = PrimitiveBounds::outward(initial.minimum.data[i] + (std::min)(0.0, displacement.data[i]) - ContactTolerance, false);
			result.maximum.data[i] = PrimitiveBounds::outward(initial.maximum.data[i] + (std::max)(0.0, displacement.data[i]) + ContactTolerance, true);
		}
		return result;
	}

	Result cast(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const Point &displacement)
	{
		validateTransform(movingTransform);
		validateTransform(obstacleTransform);
		if (!std::isfinite(displacement.length()))
		{
			throw std::invalid_argument("Shape cast requires finite displacement");
		}
		if (moving.indexCount() == 0 || obstacle.indexCount() == 0)
		{
			return {};
		}
		const auto aBounds = bounds(moving, movingTransform);
		const auto bBounds = bounds(obstacle, obstacleTransform);
		const auto swept = sweptBounds(aBounds, displacement);
		if (!swept.overlaps(bBounds))
		{
			return {};
		}
		return meshMesh(moving, movingTransform, obstacle, obstacleTransform, displacement);
	}

}
