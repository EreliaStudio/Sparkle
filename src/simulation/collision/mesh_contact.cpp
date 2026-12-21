#include "mesh_contact.hpp"

#include "convex_contact.hpp"
#include "geometry/mesh_bvh.hpp"
#include "primitive_bounds.hpp"
#include "shape_cast_algorithm.hpp"
#include "simulation/collision/constants.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace spk::MeshContact
{
	namespace
	{
		using D = ConvexContact::D;
		using ConvexContact::times;
		using Tree = Geometry::MeshBVH;
		using Bounds = Geometry::AxisAlignedBox;
		using Triangle = WorldTriangle;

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

		Bounds expandedBounds(const Bounds &box, double margin)
		{
			if (margin == 0)
			{
				return box;
			}
			constexpr double limit = (std::numeric_limits<float>::max)();
			Bounds result = box;
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				result.minimum.data[axis] = PrimitiveBounds::outward((std::max)(-limit, static_cast<double>(box.minimum.data[axis]) - margin), false);
				result.maximum.data[axis] = PrimitiveBounds::outward((std::min)(limit, static_cast<double>(box.maximum.data[axis]) + margin), true);
			}
			return result;
		}

		bool trianglesIntersect(const Triangle &a, const Triangle &b, double margin = 0)
		{
			double scale = 0;
			for (std::size_t i = 0; i < 3; ++i)
			{
				scale = (std::max)({scale, (a[i] - a[(i + 1) % 3]).length(), (b[i] - b[(i + 1) % 3]).length()});
			}
			const double tolerance = (std::max)(margin, ::spk::Collision::Constants::TriangleIntersectionRelativeTolerance * scale);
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

		template <typename Clip>
		bool clipTriangleAxes(const Triangle &ea, const D &na, const Triangle &eb, const D &nb, const Clip &clip, bool parallel = false)
		{
			if (!clip(na) || !clip(nb))
			{
				return false;
			}
			for (const auto &x : ea)
			{
				if (!clip(na.cross(x)))
				{
					return false;
				}
				if (!parallel)
				{
					for (const auto &y : eb)
					{
						if (!clip(x.cross(y)))
						{
							return false;
						}
					}
				}
			}
			for (const auto &y : eb)
			{
				if (!clip(nb.cross(y)))
				{
					return false;
				}
			}
			return true;
		}

		// A crossing interval containing the current time must overlap strictly on
		// every SAT axis, except for the common plane of same-facing coplanar
		// triangles. This is a direction-independent necessary condition, not
		// a penetration depth estimate.
		bool canSeedCrossing(const Triangle &a, const Triangle &b)
		{
			const Triangle ea{a[1] - a[0], a[2] - a[1], a[0] - a[2]};
			const Triangle eb{b[1] - b[0], b[2] - b[1], b[0] - b[2]};
			const auto na = ea[0].cross(ea[1]);
			const auto nb = eb[0].cross(eb[1]);
			const double normalScale = na.length() * nb.length();
			if (normalScale == 0)
			{
				return false;
			}
			constexpr double angularTolerance = 8 * std::numeric_limits<float>::epsilon();
			const bool parallel = na.cross(nb).length() <= normalScale * angularTolerance;
			if (parallel && na.dot(nb) <= 0)
			{
				return false;
			}
			const auto clip = [&](const D &axis) {
				const double length = axis.length();
				if (length == 0)
				{
					return true;
				}
				const auto origin = b[0];
				const auto source = std::minmax({(a[0] - origin).dot(axis), (a[1] - origin).dot(axis), (a[2] - origin).dot(axis)});
				const auto target = std::minmax({0.0, (b[1] - origin).dot(axis), (b[2] - origin).dot(axis)});
				const double negative = source.second - target.first;
				const double positive = target.second - source.first;
				if (parallel && axis.cross(na).length() <= length * na.length() * angularTolerance)
				{
					const double tolerance = ShapeCasting::ContactTolerance * length;
					return negative >= -tolerance && positive >= -tolerance;
				}
				return negative > 0 && positive > 0;
			};
			return clipTriangleAxes(ea, na, eb, nb, clip);
		}

		std::optional<std::pair<double, double>> crossingInterval(const Triangle &a, const Triangle &b, const D &direction, double limit)
		{
			const Triangle ea{a[1] - a[0], a[2] - a[1], a[0] - a[2]};
			const Triangle eb{b[1] - b[0], b[2] - b[1], b[0] - b[2]};
			const auto na = ea[0].cross(ea[1]);
			const auto nb = eb[0].cross(eb[1]);
			const double normalScale = na.length() * nb.length();
			if (normalScale == 0)
			{
				return std::nullopt;
			}
			constexpr double angularTolerance = 8 * std::numeric_limits<float>::epsilon();
			const bool parallel = na.cross(nb).length() <= normalScale * angularTolerance;
			// Coplanar faces with opposing normals are resting in contact.
			// Same-facing faces can overlap along the escape axis, as with
			// two aligned boxes sharing a side plane.
			if (parallel && (na.dot(nb) <= 0 || std::abs(direction.dot(na)) > na.length() * angularTolerance))
			{
				return std::nullopt;
			}
			double entry = -std::numeric_limits<double>::infinity();
			double exit = std::numeric_limits<double>::infinity();
			const auto clip = [&](const D &axis) {
				const auto length = axis.length();
				if (length == 0)
				{
					return true;
				}
				const auto origin = b[0];
				const auto source = std::minmax({(a[0] - origin).dot(axis), (a[1] - origin).dot(axis), (a[2] - origin).dot(axis)});
				const auto target = std::minmax({0.0, (b[1] - origin).dot(axis), (b[2] - origin).dot(axis)});
				const double towardNegative = source.second - target.first;
				const double towardPositive = target.second - source.first;
				const double tolerance = ShapeCasting::ContactTolerance * length;
				if (parallel && axis.cross(na).length() <= length * na.length() * angularTolerance)
				{
					return towardNegative >= -tolerance && towardPositive >= -tolerance;
				}
				const double speed = direction.dot(axis);
				if (speed == 0)
				{
					return towardNegative > tolerance && towardPositive > tolerance;
				}
				const double first = speed > 0 ? -towardNegative / speed : towardPositive / speed;
				const double last = speed > 0 ? towardPositive / speed : -towardNegative / speed;
				entry = (std::max)(entry, first);
				exit = (std::min)(exit, last);
				return entry < exit && entry < limit && exit > ShapeCasting::ContactTolerance;
			};
			if (!clipTriangleAxes(ea, na, eb, nb, clip) || !std::isfinite(exit))
			{
				return std::nullopt;
			}
			return std::pair{entry, exit};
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

		static void raycast(const Tree &tree, std::size_t node, const Matrix4x4 &matrix, const Geometry::Ray &ray, double maximumDistance, std::optional<RayHit> &best)
		{
			const double limit = best ? best->distance : maximumDistance;
			if (!ray.intersect(bounds(tree, node, matrix), limit))
			{
				return;
			}
			if (branch(tree, node))
			{
				raycast(tree, node + 1, matrix, ray, maximumDistance, best);
				raycast(tree, tree._data->nodes[node].first, matrix, ray, maximumDistance, best);
				return;
			}
			const D origin(ray.origin());
			const D direction = ray.direction();
			// Project onto the plane perpendicular to the ray, using its
			// dominant coordinate to avoid division by a small component.
			// Shared edges then use the same projected endpoints in reverse
			// order, independent of each triangle's plane/normal.
			std::size_t kz = 0;
			for (std::size_t axis = 1; axis < 3; ++axis)
			{
				if (std::abs(direction.data[axis]) > std::abs(direction.data[kz]))
				{
					kz = axis;
				}
			}
			const std::size_t kx = (kz + 1) % 3, ky = (kz + 2) % 3;
			const double sx = direction.data[kx] / direction.data[kz];
			const double sy = direction.data[ky] / direction.data[kz];
			const auto project = [&](const D &point) {
				const D p = point - origin;
				return std::array<double, 2>{p.data[kx] - sx * p.data[kz], p.data[ky] - sy * p.data[kz]};
			};
			const auto edge = [](const std::array<double, 2> &a, const std::array<double, 2> &b) {
				const double first = a[0] * b[1], second = a[1] * b[0];
				const double value = first - second;
				const double roundoff = std::numeric_limits<double>::epsilon() * (std::abs(first) + std::abs(second));
				return std::abs(value) <= roundoff ? 0.0 : value;
			};
			visitLeaf(tree, node, matrix, [&](const Triangle &triangle) {
				const D normal = (triangle[1] - triangle[0]).cross(triangle[2] - triangle[0]);
				const double denominator = normal.dot(direction);
				// The transformed winding defines the front face. Back faces,
				// parallel rays and degenerate triangles cannot be picked.
				if (denominator >= 0)
				{
					return false;
				}
				const double distance = normal.dot(triangle[0] - origin) / denominator;
				if (distance < 0 || distance > maximumDistance || (best && distance >= best->distance))
				{
					return false;
				}
				const auto a = project(triangle[0]), b = project(triangle[1]), c = project(triangle[2]);
				const double ab = edge(a, b), bc = edge(b, c), ca = edge(c, a);
				const bool negative = ab < 0 || bc < 0 || ca < 0;
				const bool positive = ab > 0 || bc > 0 || ca > 0;
				if (!(negative && positive))
				{
					best = RayHit{distance, Vector3(times(normal, 1.0 / normal.length()))};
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
		static bool sweepPair(const Tree &a, std::size_t ia, const Matrix4x4 &ma, const Tree &b, std::size_t ib, const Matrix4x4 &mb, const D &motion, Visitor &visitor, const double &maximumTime = 1.0)
		{
			const auto sourceBounds = [&](const Bounds &box) {
				return ShapeCasting::sweptBounds(box, times(motion, maximumTime));
			};
			const auto indexedVisitor = [&](const Triangle &ta, const Triangle &tb, std::size_t, std::size_t) {
				return visitor(ta, tb);
			};
			return traversePair(a, ia, ma, sourceBounds(bounds(a, ia, ma)), b, ib, mb, bounds(b, ib, mb), sourceBounds, indexedVisitor);
		}

		static bool pair(const Tree &a, std::size_t ia, const Matrix4x4 &ma, const Tree &b, std::size_t ib, const Matrix4x4 &mb, std::optional<std::pair<std::size_t, std::size_t>> *hint, double margin = 0)
		{
			if (hint != nullptr && *hint)
			{
				const auto ta = worldTriangle(a, (*hint)->first, ma);
				const auto tb = worldTriangle(b, (*hint)->second, mb);
				if (ta && tb && expandedBounds(triangleBounds(*ta), margin).overlaps(triangleBounds(*tb)) && trianglesIntersect(*ta, *tb, margin))
				{
					return true;
				}
				hint->reset();
			}
			const auto sourceBounds = [margin](const Bounds &box) {
				return expandedBounds(box, margin);
			};
			const auto visitor = [&](const Triangle &ta, const Triangle &tb, std::size_t indexA, std::size_t indexB) {
				if (!trianglesIntersect(ta, tb, margin))
				{
					return false;
				}
				if (hint != nullptr)
				{
					*hint = std::pair{indexA, indexB};
				}
				return true;
			};
			return traversePair(a, ia, ma, sourceBounds(bounds(a, ia, ma)), b, ib, mb, bounds(b, ib, mb), sourceBounds, visitor);
		}
	};

	std::optional<RayHit> raycast(const Geometry::Mesh &mesh, const Matrix4x4 &matrix, const Geometry::Ray &ray, double maximumDistance)
	{
		std::optional<RayHit> result;
		if (mesh.indexCount() != 0)
		{
			const auto prepared = Traversal::prepare(mesh);
			Traversal::raycast(Traversal::index(prepared), 0, matrix, ray, (std::min)(maximumDistance, ray.length()), result);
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

	Bounds contactBounds(const Bounds &box)
	{
		return expandedBounds(box, Collision::Constants::ContactTolerance);
	}

	bool touches(const Geometry::Mesh &a, const Matrix4x4 &ma, const Bounds &ba, const Geometry::Mesh &b, const Matrix4x4 &mb, const Bounds &bb, std::optional<std::pair<std::size_t, std::size_t>> *hint)
	{
		if (a.indexCount() == 0 || b.indexCount() == 0 || !contactBounds(ba).overlaps(bb))
		{
			return false;
		}
		const auto first = Traversal::prepare(a);
		const auto second = Traversal::prepare(b);
		return Traversal::pair(Traversal::index(first), 0, ma, Traversal::index(second), 0, mb, hint, Collision::Constants::ContactTolerance);
	}

	std::optional<ShapeCasting::Point> separation(const Geometry::Mesh &a, const Matrix4x4 &ma, const Bounds &ba, const Geometry::Mesh &b, const Matrix4x4 &mb, const Bounds &bb)
	{
		if (a.empty() || b.empty() || !ba.overlaps(bb))
		{
			return std::nullopt;
		}
		const auto first = prepare(a), second = prepare(b);
		const auto &firstTree = Traversal::index(first);
		const auto &secondTree = Traversal::index(second);
		const auto worldVertices = [](const Geometry::Mesh &mesh, const Matrix4x4 &matrix) {
			std::vector<D> vertices;
			vertices.reserve(mesh.vertices().size());
			for (const auto &vertex : mesh.vertices())
			{
				vertices.push_back(transform(matrix, D(vertex)));
			}
			return vertices;
		};
		// Resting contacts (including voxel surfaces) do not need a sweep for
		// each possible escape axis or projections of every mesh vertex.
		const auto identityBounds = [](const Bounds &box) {
			return box;
		};
		Triangle seedA{}, seedB{};
		const auto seed = [&](const Triangle &ta, const Triangle &tb, std::size_t, std::size_t) {
			if (!canSeedCrossing(ta, tb))
			{
				return false;
			}
			seedA = ta;
			seedB = tb;
			return true;
		};
		if (!Traversal::traversePair(firstTree, 0, ma, Traversal::bounds(firstTree, 0, ma), secondTree, 0, mb, Traversal::bounds(secondTree, 0, mb), identityBounds, seed))
		{
			return std::nullopt;
		}
		// A rounded transform can leave a strict triangle crossing at an
		// otherwise resting wall. Test the actual geometry at one numerical
		// contact tolerance along a shallow face axis before enumerating
		// every edge axis or projecting the complete meshes.
		const auto shallowEscape = [&](const D &axis) {
			const double length = axis.length();
			if (length == 0)
			{
				return false;
			}
			const auto unit = times(axis, 1 / length);
			const auto origin = seedB[0];
			const auto ar = std::minmax({(seedA[0] - origin).dot(unit), (seedA[1] - origin).dot(unit), (seedA[2] - origin).dot(unit)});
			const auto br = std::minmax({0.0, (seedB[1] - origin).dot(unit), (seedB[2] - origin).dot(unit)});
			const double negative = ar.second - br.first;
			const double positive = br.second - ar.first;
			const double tolerance = ShapeCasting::ContactTolerance;
			if ((std::min)(negative, positive) > tolerance)
			{
				return false;
			}
			const auto offset = times(unit, negative <= positive ? -tolerance : tolerance);
			// The sweep is only a conservative candidate query. Every
			// surviving triangle pair is checked at the actual translated pose.
			const auto crossing = [&](const Triangle &ta, const Triangle &tb) {
				const Triangle moved{ta[0] + offset, ta[1] + offset, ta[2] + offset};
				return canSeedCrossing(moved, tb);
			};
			return !Traversal::sweepPair(firstTree, 0, ma, secondTree, 0, mb, offset, crossing);
		};
		if (shallowEscape((seedA[1] - seedA[0]).cross(seedA[2] - seedA[0])) ||
			shallowEscape((seedB[1] - seedB[0]).cross(seedB[2] - seedB[0])))
		{
			return std::nullopt;
		}
		const auto av = worldVertices(a, ma), bv = worldVertices(b, mb);
		const auto centroid = [](const auto &vertices) {
			D sum{};
			for (const auto &vertex : vertices)
			{
				sum += vertex;
			}
			return times(sum, 1.0 / static_cast<double>(vertices.size()));
		};
		const auto projection = [](const auto &vertices, const D &axis) {
			std::pair<double, double> range{vertices.front().dot(axis), vertices.front().dot(axis)};
			for (const auto &vertex : vertices)
			{
				const double value = vertex.dot(axis);
				range.first = (std::min)(range.first, value);
				range.second = (std::max)(range.second, value);
			}
			return range;
		};
		const auto distanceAlong = [&](const D &direction, double shortest) -> std::optional<double> {
			double exit = 0;
			std::vector<std::pair<double, double>> later;
			auto visit = [&](const Triangle &source, const Triangle &target) {
				const auto interval = crossingInterval(source, target, direction, shortest);
				if (interval)
				{
					if (interval->first < -ShapeCasting::ContactTolerance)
					{
						exit = (std::max)(exit, interval->second);
						// An initially intersecting pair already requires more
						// distance than this candidate may use. No later pair
						// can reduce that lower bound.
						if (exit > shortest)
						{
							return true;
						}
					}
					else
					{
						later.push_back(*interval);
					}
				}
				return false;
			};
			const bool exceedsLimit = Traversal::sweepPair(firstTree, 0, ma, secondTree, 0, mb, times(direction, shortest), visit);
			if (exceedsLimit || exit == 0)
			{
				return std::nullopt;
			}
			// Merge connected crossing intervals, including intervals that meet
			// at a triangulation seam. A shared endpoint is not a free passage.
			std::ranges::sort(later);
			for (const auto &[entry, end] : later)
			{
				if (entry > exit + ShapeCasting::ContactTolerance)
				{
					break;
				}
				exit = (std::max)(exit, end);
			}
			return exit;
		};
		// Prefer a stable vertex-to-vertex escape when the two actual support
		// vertices lie on the centroid line. Otherwise the triangulation of
		// a symmetric faceted surface can introduce an arbitrary side motion.
		// The candidate must reach a geometric support plane; a local gap
		// in a nonconvex surface is not sufficient to take this fast path.
		const auto centerA = centroid(av);
		const auto centerB = centroid(bv);
		const auto centerDelta = centerA - centerB;
		const double centerDistance = centerDelta.length();
		if (centerDistance > 0)
		{
			const auto direction = times(centerDelta, 1 / centerDistance);
			const auto ar = projection(av, direction), br = projection(bv, direction);
			const double limit = br.second - ar.first;
			if ((std::min)(limit, ar.second - br.first) <= ShapeCasting::ContactTolerance)
			{
				return std::nullopt;
			}
			const auto compare = [&](const D &x, const D &y) {
				return x.dot(direction) < y.dot(direction);
			};
			const auto &supportA = *std::min_element(av.begin(), av.end(), compare);
			const auto &supportB = *std::max_element(bv.begin(), bv.end(), compare);
			const auto onCenterLine = [&](const D &point, const D &center) {
				const auto delta = point - center;
				return (delta - times(direction, delta.dot(direction))).length() <= ShapeCasting::ContactTolerance;
			};
			if (limit <= centerDistance && onCenterLine(supportA, centerA) && onCenterLine(supportB, centerB))
			{
				const auto distance = distanceAlong(direction, limit + ShapeCasting::ContactTolerance);
				if (distance && std::abs(*distance - limit) <= ShapeCasting::ContactTolerance)
				{
					return times(direction, limit);
				}
			}
		}
		// The BVHs only enumerate intersecting triangles. Their world AABBs
		// never provide a separation direction or penetration depth.
		std::vector<D> axes;
		constexpr double angularTolerance = 8 * std::numeric_limits<float>::epsilon();
		const auto addAxis = [&](const D &axis) {
			const auto length = axis.length();
			if (length == 0)
			{
				return;
			}
			const auto unit = times(axis, 1 / length);
			const auto sameAxis = [&](const D &other) {
				return std::abs(unit.dot(other)) >= 1 - angularTolerance;
			};
			if (std::none_of(axes.begin(), axes.end(), sameAxis))
			{
				axes.push_back(unit);
			}
		};
		const auto visit = [&](const Triangle &ta, const Triangle &tb, std::size_t, std::size_t) {
			if (!trianglesIntersect(ta, tb))
			{
				return false;
			}
			const Triangle ea{ta[1] - ta[0], ta[2] - ta[1], ta[0] - ta[2]};
			const Triangle eb{tb[1] - tb[0], tb[2] - tb[1], tb[0] - tb[2]};
			addAxis(ea[0].cross(ea[1]));
			addAxis(eb[0].cross(eb[1]));
			for (const auto &x : ea)
			{
				for (const auto &y : eb)
				{
					addAxis(x.cross(y));
				}
			}
			return false;
		};
		Traversal::traversePair(firstTree, 0, ma, Traversal::bounds(firstTree, 0, ma), secondTree, 0, mb, Traversal::bounds(secondTree, 0, mb), identityBounds, visit);
		if (axes.empty())
		{
			return std::nullopt;
		}
		addAxis(centerDelta);
		struct Candidate
		{
			D direction;
			double limit;
		};
		std::vector<Candidate> candidates;
		candidates.reserve(axes.size() * 2);
		for (const auto &axis : axes)
		{
			const auto ar = projection(av, axis), br = projection(bv, axis);
			const double negative = ar.second - br.first;
			const double positive = br.second - ar.first;
			if ((std::min)(negative, positive) <= ShapeCasting::ContactTolerance)
			{
				// A genuine whole-mesh support plane proves resting contact.
				return std::nullopt;
			}
			candidates.push_back({-axis, negative});
			candidates.push_back({axis, positive});
		}
		std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate &x, const Candidate &y) {
			return x.limit < y.limit;
		});
		std::optional<D> result;
		double shortest = std::numeric_limits<double>::infinity();
		for (const auto &candidate : candidates)
		{
			// A shorter known solution bounds the necessary BVH sweep.
			// Triangle crossing intervals, not projected bounds, determine
			// the actual exit and account for neighboring triangles.
			const double limit = (std::min)(candidate.limit + ShapeCasting::ContactTolerance, shortest);
			const auto distance = distanceAlong(candidate.direction, limit);
			if (distance && *distance <= limit && *distance < shortest)
			{
				shortest = *distance;
				result = times(candidate.direction, *distance);
			}
		}
		return result;
	}

	void visitMotionPairs(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const ShapeCasting::Motion &motion, const std::function<bool(const WorldTriangle &, const WorldTriangle &)> &visitor)
	{
		const auto first = prepare(moving);
		const auto second = prepare(obstacle);
		const auto &sourceTree = Traversal::index(first);
		const auto &targetTree = Traversal::index(second);
		const auto sourceBounds = [&](const Bounds &box) {
			return ShapeCasting::motionBounds(box, motion);
		};
		const auto visit = [&](const Triangle &a, const Triangle &b, std::size_t, std::size_t) {
			return visitor(a, b);
		};
		Traversal::traversePair(sourceTree, 0, movingTransform, sourceBounds(Traversal::bounds(sourceTree, 0, movingTransform)), targetTree, 0, obstacleTransform, Traversal::bounds(targetTree, 0, obstacleTransform), sourceBounds, visit);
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
		Result triangleCast(const std::array<Point, 3> &a, const std::array<Point, 3> &b, const Point &motion, double earlierThan, bool surfacePlanes = false)
		{
			using ConvexContact::times;
			const std::array<Point, 3> ea{a[1] - a[0], a[2] - a[1], a[0] - a[2]};
			const std::array<Point, 3> eb{b[1] - b[0], b[2] - b[1], b[0] - b[2]};
			const Point na = ea[0].cross(ea[1]), nb = eb[0].cross(eb[1]);
			if (na.dot(na) == 0 || nb.dot(nb) == 0)
			{
				return convexCast(triangleSupport(a), triangleSupport(b), motion);
			}
			double entry = 0, exit = 1;
			std::optional<Point> normal;
			std::optional<Point> initialNormal;
			double initialClosing = 0;
			bool separatingInitialAxis = false;
			// World transforms are floats. At a triangle seam the projected
			// gap and the normal component of a tangent can differ by a few
			// ulps even when the intended motion is exactly on the plane.
			constexpr double tangentTolerance = 8 * Collision::Constants::ShapeCastImpactTolerance;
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
				if (surfacePlanes)
				{
					const double length = axis.length();
					const double tolerance = tangentTolerance * length;
					const auto touch = [&](double gap, double closing, double sign) {
						if (gap < -tolerance || gap > tolerance)
						{
							return;
						}
						if (closing <= tolerance && gap - closing >= -tolerance)
						{
							// This same axis separates the complete swept pair
							// to within numerical precision, not just at t=0.
							separatingInitialAxis = true;
						}
						else if (closing > 0 && closing / length > initialClosing)
						{
							initialClosing = closing / length;
							initialNormal = times(axis, sign / length);
						}
					};
					const bool bothFlat = aminmax.second - aminmax.first <= tolerance && bminmax.second - bminmax.first <= tolerance;
					if (bothFlat && std::abs(aminmax.first - bminmax.first) <= tolerance)
					{
						// Two coplanar, opposing oriented faces have zero-width
						// intervals in both directions. Use the obstacle's
						// outward orientation, not the spurious opening sign,
						// when the source moves directly into its front face.
						const Point face = times(nb, 1 / nb.length());
						const double closing = -motion.dot(face);
						if (na.dot(nb) < 0 && std::abs(face.dot(axis)) >= length * (1 - Collision::Constants::ShapeCastImpactTolerance))
						{
							if (closing <= tangentTolerance && (b[0] - a[0]).dot(face) + closing <= tangentTolerance)
							{
								separatingInitialAxis = true;
							}
							else if (closing > initialClosing)
							{
								initialClosing = closing;
								initialNormal = face;
							}
						}
					}
					else
					{
						touch(bminmax.first - aminmax.second, velocity, -1);
						touch(aminmax.first - bminmax.second, -velocity, 1);
					}
				}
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
			// For exactly parallel face planes, every edge-edge cross axis
			// is parallel to an already tested face normal (or is zero).
			if (!MeshContact::clipTriangleAxes(ea, na, eb, nb, clip, na.cross(nb) == Point{}))
			{
				return {};
			}
			// A touching pair with an unchanged or opening separating axis
			// cannot cross during this translation. In particular this releases
			// rounded capsule contacts when the step trial raises the body.
			if (surfacePlanes && separatingInitialAxis)
			{
				return {};
			}
			if (surfacePlanes && entry == 0 && !normal && initialNormal)
			{
				normal = initialNormal;
			}
			const Point translation = times(motion, entry);
			const auto distance = convexDistance(triangleSupport(a), triangleSupport(b), translation);
			if (!std::isfinite(distance.upper) || distance.upper > ContactTolerance)
			{
				// The independent edge/face distance check can certify an
				// exact SAT impact even when GJK fails at a degenerate
				// contact simplex. Keep conservative failure otherwise.
				const std::array<Point, 3> moved{a[0] + translation, a[1] + translation, a[2] + translation};
				if (!surfacePlanes || !MeshContact::trianglesIntersect(moved, b, ContactTolerance))
				{
					return Result{.status = Status::NonConvergent, .time = entry};
				}
			}
			// An initially touching oblique plane has no strictly positive SAT
			// entry time. Recover its normal only from the actual triangle
			// plane and a certified one-sided source, not from its AABB.
			if (surfacePlanes && entry == 0 && !normal)
			{
				const auto face = times(nb, 1 / nb.length());
				const auto distances = std::minmax({(a[0] - b[0]).dot(face), (a[1] - b[0]).dot(face), (a[2] - b[0]).dot(face)});
				if (distances.first >= -ContactTolerance && distances.second > ContactTolerance)
				{
					normal = face;
				}
				else if (distances.second <= ContactTolerance && distances.first < -ContactTolerance)
				{
					normal = -face;
				}
				else if (distances.first >= -ContactTolerance && distances.second <= ContactTolerance && na.dot(nb) < 0)
				{
					normal = face;
				}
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
			if (std::isfinite(distance.upper) && distance.upper <= ContactTolerance)
			{
				result.witness = distance.witness;
			}
			return result;
		}

		double supportTolerance(float source, float target)
		{
			// World AABBs are stored as outward-rounded floats.
			const double magnitude = (std::max)(std::abs(static_cast<double>(source)), std::abs(static_cast<double>(target)));
			return ContactTolerance + 2 * magnitude * std::numeric_limits<float>::epsilon();
		}

		bool remainsOutside(const Geometry::AxisAlignedBox &source, const Geometry::AxisAlignedBox &target, const Point &motion)
		{
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				const auto sourceMax = source.maximum.data[axis], sourceMin = source.minimum.data[axis];
				const auto targetMin = target.minimum.data[axis], targetMax = target.maximum.data[axis];
				if ((motion.data[axis] <= 0 && static_cast<double>(sourceMax) - targetMin <= supportTolerance(sourceMax, targetMin)) ||
					(motion.data[axis] >= 0 && static_cast<double>(targetMax) - sourceMin <= supportTolerance(sourceMin, targetMax)))
				{
					return true;
				}
			}
			return false;
		}

		// The outward-rounded world bounds enclose every triangle. Their
		// entry time is therefore a lower bound for exact triangle SAT.
		double boundsEntryTime(const Geometry::AxisAlignedBox &a, const Geometry::AxisAlignedBox &b, const Point &motion)
		{
			double entry = 0;
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				const double velocity = motion.data[axis];
				if (velocity > 0)
				{
					entry = (std::max)(entry, (static_cast<double>(b.minimum.data[axis]) - a.maximum.data[axis]) / velocity);
				}
				else if (velocity < 0)
				{
					entry = (std::max)(entry, (static_cast<double>(b.maximum.data[axis]) - a.minimum.data[axis]) / velocity);
				}
			}
			return entry;
		}

		Result meshMesh(const Geometry::Mesh &a, const Matrix4x4 &ma, const Geometry::AxisAlignedBox &aBounds, const Geometry::Mesh &b, const Matrix4x4 &mb, const Geometry::AxisAlignedBox &bBounds, const Point &motion, bool blockingOnly, bool surfacePlanes = false, MeshContact::SupportMode supportMode = MeshContact::SupportMode::None)
		{
			if (a.empty() || b.empty())
			{
				return {};
			}
			const auto first = MeshContact::prepare(a), second = MeshContact::prepare(b);
			Result best;
			double maximumTime = 1;
			double certifiedEntry = 0;
			std::optional<Result> unresolved;
			auto visitor = [&](const std::array<Point, 3> &ta, const std::array<Point, 3> &tb) {
				if (blockingOnly && remainsOutside(aBounds, MeshContact::triangleBounds(tb), motion))
				{
					return false;
				}
				const double limit = best.hit() ? (surfacePlanes ? std::nextafter(best.time, std::numeric_limits<double>::infinity()) : best.time) : std::numeric_limits<double>::infinity();
				auto hit = triangleCast(ta, tb, motion, limit, surfacePlanes);
				if (supportMode == MeshContact::SupportMode::FullSupport && hit.hit())
				{
					const Point cross = (tb[1] - tb[0]).cross(tb[2] - tb[0]);
					const double length = cross.length();
					if (length == 0 || !hit.normal)
					{
						return false;
					}
					const Point face = ConvexContact::times(cross, 1 / length);
					if (face.y <= 0 || hit.normal->y <= 0 || face.dot(*hit.normal) <= 0)
					{
						return false;
					}
					const bool horizontal = face.y >= 1 - Collision::Constants::ShapeCastImpactTolerance;
					if (horizontal && tb[0].y > aBounds.minimum.y + hit.translation.y + Collision::Constants::ContactTolerance)
					{
						// This is an edge/nosing hit, not a complete landing
						// on the horizontal support plane.
						return false;
					}
					hit.normal = face;
				}
				if (surfacePlanes && hit.hit())
				{
					const Point cross = (tb[1] - tb[0]).cross(tb[2] - tb[0]);
					const double length = cross.length();
					if (length > 0)
					{
						const Point face = ConvexContact::times(cross, 1 / length);
						const bool fromAbove = hit.normal && hit.normal->y > 0 && face.y > 0 && face.dot(*hit.normal) > 0;
						if (supportMode != MeshContact::SupportMode::None && motion.y < 0 && fromAbove)
						{
							// At a rounded nosing the first blocking SAT axis can
							// be steep although the contacted tread is horizontal.
							// The actual upward triangle, not the SAT edge axis,
							// decides whether this downward landing is walkable.
							// A stair trial must not use a tread above its lifted
							// feet: otherwise repeated ticks could climb tall walls.
							const bool horizontal = face.y >= 1 - Collision::Constants::ShapeCastImpactTolerance;
							if (supportMode == MeshContact::SupportMode::StepLanding && horizontal && tb[0].y > aBounds.minimum.y + Collision::Constants::ContactTolerance)
							{
								hit.normal.reset();
							}
							else
							{
								hit.normal = face;
							}
						}
						else if ((supportMode == MeshContact::SupportMode::None || supportMode == MeshContact::SupportMode::Ground) && face.y > 0 && motion.dot(face) < 0)
						{
							// Prefer the actual face for an oblique plane hit
							// when the contacting source triangle is wholly on
							// its exterior side. Keep the SAT axis at genuine edges.
							const auto separation = [&](const Point &point) {
								return (point + hit.translation - tb[0]).dot(face);
							};
							const double gap = (std::min)({separation(ta[0]), separation(ta[1]), separation(ta[2])});
							if (std::abs(gap) <= Collision::Constants::ContactTolerance)
							{
								hit.normal = face;
							}
						}
					}
				}
				if (blockingOnly && surfacePlanes && hit.status == Status::InitialContact && hit.normal && motion.dot(*hit.normal) >= -Collision::Constants::ShapeCastImpactTolerance)
				{
					// A certified support plane is not an obstacle when the
					// motion stays on or leaves it. Continue to other faces.
					return false;
				}
				if (hit.status == Status::NonConvergent && (!unresolved || hit.time < unresolved->time))
				{
					unresolved = hit;
				}
				const bool preferredNormal = surfacePlanes && hit.time == best.time && hit.normal && (!best.normal || (supportMode != MeshContact::SupportMode::None ? hit.normal->y > best.normal->y : motion.dot(*hit.normal) < motion.dot(*best.normal)));
				if (hit.hit() && (!best.hit() || hit.time < best.time || preferredNormal))
				{
					best = hit;
					maximumTime = best.time;
				}
				return best.hit() && best.time <= certifiedEntry && !surfacePlanes;
			};
			using Traversal = MeshContact::Traversal;
			const auto &firstTree = Traversal::index(first);
			const auto &secondTree = Traversal::index(second);
			constexpr auto capacity = Geometry::Constants::MeshBVHDirectThreshold;
			if (!Traversal::branch(firstTree, 0) && !Traversal::branch(secondTree, 0) && firstTree.triangleCount() <= capacity && secondTree.triangleCount() <= capacity)
			{
				// Small meshes fit in stack storage. Transform each triangle
				// once and certify that no world-degenerate triangle needs the
				// approximate convex fallback before using the exact time bound.
				std::array<Traversal::BoundedTriangle, capacity> sourceTriangles, targetTriangles;
				std::size_t sourceCount = 0, targetCount = 0;
				bool exactSAT = true;
				const auto collect = [&](const auto &tree, const Matrix4x4 &matrix, auto &triangles, std::size_t &count) {
					Traversal::visitIndexedLeaf(tree, 0, matrix, [&](const auto &triangle, std::size_t index) {
						const auto normal = (triangle[1] - triangle[0]).cross(triangle[2] - triangle[0]);
						exactSAT = exactSAT && normal.dot(normal) != 0;
						triangles[count++] = {triangle, MeshContact::triangleBounds(triangle), index};
						return false;
					});
				};
				collect(firstTree, ma, sourceTriangles, sourceCount);
				collect(secondTree, mb, targetTriangles, targetCount);
				if (exactSAT)
				{
					certifiedEntry = boundsEntryTime(aBounds, bBounds, motion);
				}
				bool finished = false;
				for (std::size_t i = 0; i < sourceCount && !finished; ++i)
				{
					const auto swept = sweptBounds(sourceTriangles[i].bounds, ConvexContact::times(motion, maximumTime));
					for (std::size_t j = 0; j < targetCount; ++j)
					{
						if (swept.overlaps(targetTriangles[j].bounds) && visitor(sourceTriangles[i].triangle, targetTriangles[j].triangle))
						{
							finished = true;
							break;
						}
					}
				}
			}
			else
			{
				Traversal::sweepPair(firstTree, 0, ma, secondTree, 0, mb, motion, visitor, maximumTime);
			}
			if (unresolved && (!best.hit() || unresolved->time < best.time))
			{
				return *unresolved;
			}
			// A confirmed narrow-phase hit can also have a whole-mesh
			// separating support plane. Use it for ordinary blocking motion
			// to avoid artificial deflection at tied triangle edges and tips.
			// Traversal must instead retain the actual surface normal, since
			// a world-axis plane cannot describe an oblique walkable ramp.
			if (blockingOnly && !surfacePlanes && best.status == Status::Impact)
			{
				double closingSpeed = 0;
				for (std::size_t axis = 0; axis < 3; ++axis)
				{
					const double velocity = motion.data[axis];
					const float source = velocity > 0 ? aBounds.maximum.data[axis] : aBounds.minimum.data[axis];
					const float target = velocity > 0 ? bBounds.minimum.data[axis] : bBounds.maximum.data[axis];
					const double gap = velocity > 0 ? static_cast<double>(target) - source : static_cast<double>(source) - target;
					if (std::abs(velocity) > closingSpeed && std::abs(gap - std::abs(best.translation.data[axis])) <= supportTolerance(source, target))
					{
						closingSpeed = std::abs(velocity);
						best.normal = Point{};
						best.normal->data[axis] = velocity > 0 ? -1 : 1;
					}
				}
			}
			else if (blockingOnly && !surfacePlanes && best.status == Status::InitialContact)
			{
				double separatingSpeed = -std::numeric_limits<double>::infinity();
				for (std::size_t axis = 0; axis < 3; ++axis)
				{
					const auto consider = [&](float source, float target, double sign) {
						const double speed = sign * motion.data[axis];
						if (std::abs(static_cast<double>(target) - source) <= supportTolerance(source, target) && speed > separatingSpeed)
						{
							separatingSpeed = speed;
							best.normal = Point{};
							best.normal->data[axis] = sign;
						}
					};
					consider(aBounds.maximum.data[axis], bBounds.minimum.data[axis], -1);
					consider(aBounds.minimum.data[axis], bBounds.maximum.data[axis], 1);
				}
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
		return meshMesh(moving, movingTransform, aBounds, obstacle, obstacleTransform, bBounds, displacement, false);
	}

}

namespace spk::MeshContact
{
	ShapeCasting::Result castSurface(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Bounds &movingBounds, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const Bounds &obstacleBounds, const D &displacement)
	{
		ShapeCasting::validateTransform(movingTransform);
		ShapeCasting::validateTransform(obstacleTransform);
		return ShapeCasting::meshMesh(moving, movingTransform, movingBounds, obstacle, obstacleTransform, obstacleBounds, displacement, false);
	}

	ShapeCasting::Result castBlocking(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Bounds &movingBounds, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const Bounds &obstacleBounds, const D &displacement, bool surfacePlanes, SupportMode supportMode)
	{
		return ShapeCasting::meshMesh(moving, movingTransform, movingBounds, obstacle, obstacleTransform, obstacleBounds, displacement, true, surfacePlanes, supportMode);
	}
}
