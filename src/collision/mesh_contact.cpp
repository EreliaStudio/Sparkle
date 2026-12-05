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
#include <type_traits>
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

		bool triangleBox(const Triangle &triangle, const D &half)
		{
			const std::array<D, 3> axes{D{1, 0, 0}, D{0, 1, 0}, D{0, 0, 1}};
			const auto separated = [&](const D &axis) {
				const double a = triangle[0].dot(axis), b = triangle[1].dot(axis), c = triangle[2].dot(axis);
				const double radius = half.x * std::abs(axis.x) + half.y * std::abs(axis.y) + half.z * std::abs(axis.z);
				const double tolerance = ::spk::Collision::Constants::TriangleBoxRelativeTolerance * (std::max)({std::abs(a), std::abs(b), std::abs(c), radius});
				return (std::min)({a, b, c}) > radius + tolerance || (std::max)({a, b, c}) < -radius - tolerance;
			};
			for (const auto &axis : axes)
			{
				if (separated(axis))
				{
					return false;
				}
				for (std::size_t i = 0; i < 3; ++i)
				{
					if (separated(axis.cross(triangle[(i + 1) % 3] - triangle[i])))
					{
						return false;
					}
				}
			}
			return !separated((triangle[1] - triangle[0]).cross(triangle[2] - triangle[0]));
		}

		template <typename TShape>
		auto primitiveIntersection(const TShape &shape, const Matrix4x4 &m)
		{
			const D x{m[0][0], m[0][1], m[0][2]}, y{m[1][0], m[1][1], m[1][2]}, z{m[2][0], m[2][1], m[2][2]};
			const D yz = y.cross(z), zx = z.cross(x), xy = x.cross(y);
			const double determinant = x.dot(yz);
			const bool invertible = std::abs(determinant) > ::spk::Collision::Constants::AffineDeterminantRelativeTolerance * x.length() * y.length() * z.length();
			const D center = transform(m, D(shape.center));
			// Prepare the primitive's inverse once, not once per triangle.
			return [&, yz, zx, xy, determinant, invertible, center](const Triangle &triangle) {
				// A collapsed or ill-conditioned primitive uses affine support.
				if (!invertible)
				{
					return ConvexContact::intersects([&](const D &direction) {
						const auto p = std::max_element(triangle.begin(), triangle.end(), [&](const D &a, const D &b) {
							return a.dot(direction) < b.dot(direction);
						});
						return *p - ConvexContact::support(shape, m, -direction);
					});
				}
				Triangle local;
				for (std::size_t i = 0; i < 3; ++i)
				{
					const D p = triangle[i] - center;
					local[i] = {p.dot(yz) / determinant, p.dot(zx) / determinant, p.dot(xy) / determinant};
				}
				if constexpr (std::is_same_v<TShape, CollisionGeometry::Box>)
				{
					return triangleBox(local, times(D(shape.size), 0.5));
				}
				else
				{
					const double radius = shape.radius;
					const double distance = [&] {
						if constexpr (std::is_same_v<TShape, CollisionGeometry::Sphere>)
						{
							return pointTriangleSquared({}, local);
						}
						else
						{
							return segmentTriangleSquared({0, -shape.halfSegmentLength, 0}, {0, shape.halfSegmentLength, 0}, local);
						}
					}();
					const double tolerance = ::spk::Collision::Constants::TrianglePrimitiveRelativeTolerance * (std::max)(radius * radius, distance);
					return distance <= radius * radius + tolerance;
				}
			};
		}
	}

	bool hasGeometry(const CollisionGeometry::Shape &shape) noexcept
	{
		const auto *mesh = std::get_if<Geometry::Mesh>(&shape);
		return mesh == nullptr || mesh->indexCount() != 0;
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

		// The initial AABB and the moving AABB share a conservative time
		// interval. Clip it against the current best verified impact.
		// Bounds are outward-rounded floats; retain an extra contact band
		// to avoid discarding ties or candidates near a numerical boundary.
		static bool sweepCanImprove(const Bounds &a, const Bounds &b, const D &motion, double limit)
		{
			constexpr double padding = ::spk::Collision::Constants::ShapeCastImpactTolerance;
			double entry = 0, exit = limit;
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				const double lower = static_cast<double>(b.minimum.data[axis]) - a.maximum.data[axis] - padding;
				const double upper = static_cast<double>(b.maximum.data[axis]) - a.minimum.data[axis] + padding;
				const double speed = motion.data[axis];
				if (speed == 0)
				{
					if (lower > 0 || upper < 0)
					{
						return false;
					}
					continue;
				}
				const double first = lower / speed, last = upper / speed;
				entry = (std::max)(entry, (std::min)(first, last));
				exit = (std::min)(exit, (std::max)(first, last));
				if (entry > exit)
				{
					return false;
				}
			}
			return true;
		}

		template <typename Visitor>
		static bool sweepNodes(const Tree &a, std::size_t ia, const Matrix4x4 &ma, const Bounds &ba, const Tree &b, std::size_t ib, const Matrix4x4 &mb, const Bounds &bb, const D &motion, const double &limit, Visitor &visitor)
		{
			if (!sweepCanImprove(ba, bb, motion, limit))
			{
				return false;
			}
			const bool splitA = branch(a, ia), splitB = branch(b, ib);
			if (splitA && (!splitB || ba.surfaceArea() >= bb.surfaceArea()))
			{
				const auto left = ia + 1;
				const auto right = a._data->nodes[ia].first;
				return sweepNodes(a, left, ma, bounds(a, left, ma), b, ib, mb, bb, motion, limit, visitor) || sweepNodes(a, right, ma, bounds(a, right, ma), b, ib, mb, bb, motion, limit, visitor);
			}
			if (splitB)
			{
				const auto left = ib + 1;
				const auto right = b._data->nodes[ib].first;
				return sweepNodes(a, ia, ma, ba, b, left, mb, bounds(b, left, mb), motion, limit, visitor) || sweepNodes(a, ia, ma, ba, b, right, mb, bounds(b, right, mb), motion, limit, visitor);
			}
			const auto sourceBounds = [&](const Triangle &triangle) {
				return ShapeCasting::sweptBounds(triangleBounds(triangle), times(motion, limit));
			};
			const auto indexedVisitor = [&](const Triangle &ta, const Triangle &tb, std::size_t, std::size_t) {
				return visitor(ta, tb);
			};
			return leafPair(a, ia, ma, b, ib, mb, bb, sourceBounds, indexedVisitor);
		}

		template <typename Visitor>
		static bool sweepPair(const Tree &a, std::size_t ia, const Matrix4x4 &ma, const Tree &b, std::size_t ib, const Matrix4x4 &mb, const D &motion, const double &limit, Visitor &visitor)
		{
			return sweepNodes(a, ia, ma, bounds(a, ia, ma), b, ib, mb, bounds(b, ib, mb), motion, limit, visitor);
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

	namespace
	{
		template <typename Shape>
		std::optional<RayHit> rayPrimitive(const Shape &shape, const Matrix4x4 &matrix, const Geometry::Ray &ray)
		{
			const D x{matrix[0][0], matrix[0][1], matrix[0][2]}, y{matrix[1][0], matrix[1][1], matrix[1][2]}, z{matrix[2][0], matrix[2][1], matrix[2][2]};
			const D yz = y.cross(z), zx = z.cross(x), xy = x.cross(y);
			const double determinant = x.dot(yz);
			if (determinant == 0)
			{
				return std::nullopt;
			}
			const auto local = [&](const D &v) {
				return D{v.dot(yz) / determinant, v.dot(zx) / determinant, v.dot(xy) / determinant};
			};
			const D p = local(D(ray.origin()) - transform(matrix, D(shape.center)));
			const D d = local(ray.direction());
			std::optional<RayHit> best;
			const auto accept = [&](double t, const D &normal) {
				if (!std::isfinite(t) || t < 0 || t > ray.length() || (best && t >= best->distance))
				{
					return;
				}
				const D n = times(yz, normal.x / determinant) + times(zx, normal.y / determinant) + times(xy, normal.z / determinant);
				const double magnitude = n.length();
				best = RayHit{t, magnitude > 0 ? Vector3(times(n, 1 / magnitude)) : Vector3{}};
			};
			if constexpr (std::is_same_v<Shape, CollisionGeometry::Box>)
			{
				const D half = times(D(shape.size), 0.5);
				double entry = -(std::numeric_limits<double>::infinity)(), exit = (std::numeric_limits<double>::infinity)();
				D entryNormal{}, exitNormal{};
				for (std::size_t i = 0; i < 3; ++i)
				{
					if (d.data[i] == 0)
					{
						if (std::abs(p.data[i]) > half.data[i])
						{
							return std::nullopt;
						}
						continue;
					}
					double a = (-half.data[i] - p.data[i]) / d.data[i];
					double b = (half.data[i] - p.data[i]) / d.data[i];
					D na{}, nb{};
					na.data[i] = -1;
					nb.data[i] = 1;
					if (a > b)
					{
						std::swap(a, b);
						std::swap(na, nb);
					}
					if (a > entry)
					{
						entry = a;
						entryNormal = na;
					}
					if (b < exit)
					{
						exit = b;
						exitNormal = nb;
					}
					if (entry > exit)
					{
						return std::nullopt;
					}
				}
				accept(entry, entryNormal);
				accept(exit, exitNormal);
			}
			else
			{
				const double radius = shape.radius;
				const auto roots = [&](const D &origin, const D &direction, const auto &visitor) {
					const double a = direction.dot(direction);
					if (a == 0)
					{
						return;
					}
					const double b = origin.dot(direction);
					const double c = origin.dot(origin) - radius * radius;
					const double discriminant = b * b - a * c;
					if (discriminant < 0)
					{
						return;
					}
					const double q = -b - std::copysign(std::sqrt(discriminant), b);
					if (q == 0)
					{
						visitor(-b / a);
					}
					else
					{
						visitor(q / a);
						visitor(c / q);
					}
				};
				if constexpr (std::is_same_v<Shape, CollisionGeometry::Sphere>)
				{
					roots(p, d, [&](double t) {
						accept(t, p + times(d, t));
					});
				}
				else
				{
					const double half = shape.halfSegmentLength;
					roots({p.x, 0, p.z}, {d.x, 0, d.z}, [&](double t) {
						const D hit = p + times(d, t);
						if (std::abs(hit.y) <= half)
						{
							accept(t, {hit.x, 0, hit.z});
						}
					});
					for (const double sign : {-1.0, 1.0})
					{
						const D center{0, sign * half, 0};
						roots(p - center, d, [&](double t) {
							const D normal = p + times(d, t) - center;
							if (sign * normal.y >= 0)
							{
								accept(t, normal);
							}
						});
					}
				}
			}
			return best;
		}
	}

	std::optional<RayHit> raycast(const CollisionGeometry::Shape &shape, const Matrix4x4 &matrix, const Geometry::Ray &ray)
	{
		const auto visitShape = [&](const auto &value) -> std::optional<RayHit> {
			using T = std::decay_t<decltype(value)>;
			if constexpr (std::is_same_v<T, Geometry::Mesh>)
			{
				std::optional<RayHit> result;
				if (value.indexCount() != 0)
				{
					Traversal::raycast(Traversal::index(value), 0, matrix, ray, result);
				}
				return result;
			}
			else
			{
				return rayPrimitive(value, matrix, ray);
			}
		};
		return std::visit(visitShape, shape);
	}

	Geometry::Mesh prepare(Geometry::Mesh mesh)
	{
		return Traversal::prepare(std::move(mesh));
	}

	Geometry::Mesh prepare(Geometry::MeshBVH mesh)
	{
		return Traversal::prepare(std::move(mesh));
	}

	bool intersects(const CollisionGeometry::Shape &a, const Matrix4x4 &ma, const Bounds &ba, const CollisionGeometry::Shape &b, const Matrix4x4 &mb, const Bounds &bb, std::optional<std::pair<std::size_t, std::size_t>> *hint)
	{
		const auto visitShapes = [&](const auto &sa, const auto &sb) {
			using A = std::decay_t<decltype(sa)>;
			using B = std::decay_t<decltype(sb)>;
			if constexpr (std::is_same_v<A, Geometry::Mesh> && std::is_same_v<B, Geometry::Mesh>)
			{
				return sa.indexCount() && sb.indexCount() && Traversal::pair(Traversal::index(sa), 0, ma, Traversal::index(sb), 0, mb, hint);
			}
			else if constexpr (std::is_same_v<A, Geometry::Mesh>)
			{
				auto visitor = primitiveIntersection(sb, mb);
				return sa.indexCount() && Traversal::query(Traversal::index(sa), 0, ma, bb, visitor);
			}
			else if constexpr (std::is_same_v<B, Geometry::Mesh>)
			{
				auto visitor = primitiveIntersection(sa, ma);
				return sb.indexCount() && Traversal::query(Traversal::index(sb), 0, mb, ba, visitor);
			}
			else
			{
				return ConvexContact::intersects([&](const D &direction) {
					return ConvexContact::support(sa, ma, direction) - ConvexContact::support(sb, mb, -direction);
				});
			}
		};
		return std::visit(visitShapes, a, b);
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

		struct WorldSphere
		{
			Point center;
			double radius;
		};

		std::optional<WorldSphere> worldSphere(const CollisionGeometry::Sphere &sphere, const Matrix4x4 &matrix)
		{
			const Point x{matrix[0][0], matrix[0][1], matrix[0][2]};
			const Point y{matrix[1][0], matrix[1][1], matrix[1][2]};
			const Point z{matrix[2][0], matrix[2][1], matrix[2][2]};
			const double squared = x.dot(x);
			// Only select the analytic path when the represented linear map
			// is a similarity. Approximate rotations/scales use affine GJK.
			if (squared != y.dot(y) || squared != z.dot(z) || x.dot(y) != 0 || x.dot(z) != 0 || y.dot(z) != 0)
			{
				return std::nullopt;
			}
			const Point center = x * Point{sphere.center.x, sphere.center.x, sphere.center.x} +
								 y * Point{sphere.center.y, sphere.center.y, sphere.center.y} +
								 z * Point{sphere.center.z, sphere.center.z, sphere.center.z} +
								 Point{matrix[3][0], matrix[3][1], matrix[3][2]};
			return WorldSphere{center, sphere.radius * std::sqrt(squared)};
		}

		Result sphereCast(const WorldSphere &a, const WorldSphere &b, const Point &displacement)
		{
			using ConvexContact::times;
			const Point offset = a.center - b.center;
			const double radius = a.radius + b.radius;
			const double initialDistance = offset.length();
			const double length = displacement.length();
			Result result;
			if (initialDistance <= radius)
			{
				result.status = initialDistance < radius ? Status::InitialOverlap : Status::InitialContact;
				result.penetrationDepth = radius - initialDistance;
			}
			else
			{
				if (length == 0)
				{
					return result;
				}
				const auto direction = times(displacement, 1 / length);
				const double projection = offset.dot(direction);
				if (projection >= 0)
				{
					return result;
				}
				const auto perpendicular = offset - times(direction, projection);
				const double discriminant = radius * radius - perpendicular.dot(perpendicular);
				if (discriminant < 0)
				{
					return result;
				}
				const double travelled = (initialDistance - radius) * (initialDistance + radius) / (-projection + std::sqrt(discriminant));
				if (travelled > length)
				{
					return result;
				}
				result.status = Status::Impact;
				result.time = travelled / length;
				result.distance = travelled;
				result.translation = times(direction, travelled);
			}
			const auto separation = offset + result.translation;
			const double magnitude = separation.length();
			if (magnitude > 0)
			{
				const auto normal = times(separation, 1 / magnitude);
				result.normal = normal;
				result.witness = Witness{a.center + result.translation - times(normal, a.radius), b.center + times(normal, b.radius)};
			}
			return result;
		}

		// Axis-aligned affine boxes and world spheres admit a piecewise
		// quadratic sweep. The center-to-box distance changes polynomial
		// only when a coordinate crosses one of the six face planes.
		struct WorldBox
		{
			Point minimum;
			Point maximum;
		};

		std::optional<WorldBox> worldBox(const CollisionGeometry::Box &box, const Matrix4x4 &matrix)
		{
			for (std::size_t i = 0; i < 3; ++i)
			{
				for (std::size_t j = 0; j < 3; ++j)
				{
					if (i != j && matrix[i][j] != 0)
					{
						return std::nullopt;
					}
				}
			}
			WorldBox result;
			for (std::size_t i = 0; i < 3; ++i)
			{
				const double scale = matrix[i][i];
				const double center = scale * box.center.data[i] + matrix[3][i];
				const double half = std::abs(scale) * box.size.data[i] * 0.5;
				result.minimum.data[i] = center - half;
				result.maximum.data[i] = center + half;
			}
			return result;
		}

		Result sphereBoxCast(const WorldSphere &sphere, const WorldBox &box, const Point &motion)
		{
			using ConvexContact::times;
			const auto nearest = [&](const Point &center) {
				Point point;
				for (std::size_t i = 0; i < 3; ++i)
				{
					point.data[i] = std::clamp(center.data[i], box.minimum.data[i], box.maximum.data[i]);
				}
				return point;
			};
			const auto contact = [&](double time) {
				Result result;
				result.time = time;
				result.translation = times(motion, time);
				result.distance = motion.length() * time;
				const Point center = sphere.center + result.translation;
				Point obstacle = nearest(center);
				const Point offset = center - obstacle;
				const double length = offset.length();
				Point normal{};
				double depth = sphere.radius - length;
				if (length > 0)
				{
					normal = times(offset, 1 / length);
				}
				else
				{
					double margin = (std::numeric_limits<double>::infinity)();
					for (std::size_t axis = 0; axis < 3; ++axis)
					{
						for (const double sign : {-1.0, 1.0})
						{
							const double plane = sign < 0 ? box.minimum.data[axis] : box.maximum.data[axis];
							const double distance = std::abs(center.data[axis] - plane);
							if (distance < margin)
							{
								margin = distance;
								normal = {};
								normal.data[axis] = sign;
							}
						}
					}
					obstacle = center + times(normal, margin);
					depth = sphere.radius + margin;
				}
				result.status = time != 0 ? Status::Impact : (depth > ContactTolerance ? Status::InitialOverlap : Status::InitialContact);
				result.normal = normal;
				result.witness = Witness{center - times(normal, sphere.radius), obstacle};
				if (time == 0)
				{
					result.penetrationDepth = (std::max)(0.0, depth);
				}
				return result;
			};
			const Point initial = sphere.center - nearest(sphere.center);
			const double radiusSquared = sphere.radius * sphere.radius;
			if (initial.dot(initial) <= radiusSquared)
			{
				return contact(0);
			}
			std::array<double, 8> cuts{0, 1};
			std::size_t count = 2;
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				if (motion.data[axis] == 0)
				{
					continue;
				}
				for (const double plane : {box.minimum.data[axis], box.maximum.data[axis]})
				{
					const double time = (plane - sphere.center.data[axis]) / motion.data[axis];
					if (time > 0 && time < 1)
					{
						cuts[count++] = time;
					}
				}
			}
			std::sort(cuts.begin(), cuts.begin() + static_cast<std::ptrdiff_t>(count));
			for (std::size_t i = 1; i < count; ++i)
			{
				const double start = cuts[i - 1], end = cuts[i];
				const Point midpoint = sphere.center + times(motion, (start + end) * 0.5);
				const Point center = sphere.center + times(motion, start);
				Point offset{}, velocity{};
				for (std::size_t axis = 0; axis < 3; ++axis)
				{
					if (midpoint.data[axis] < box.minimum.data[axis] || midpoint.data[axis] > box.maximum.data[axis])
					{
						offset.data[axis] = center.data[axis] - std::clamp(midpoint.data[axis], box.minimum.data[axis], box.maximum.data[axis]);
						velocity.data[axis] = motion.data[axis];
					}
				}
				const double c = offset.dot(offset) - radiusSquared;
				if (c <= 0)
				{
					return contact(start);
				}
				const double a = velocity.dot(velocity), b = offset.dot(velocity);
				if (a == 0 || b >= 0)
				{
					continue;
				}
				const Point perpendicular = offset - times(velocity, b / a);
				const double remaining = radiusSquared - perpendicular.dot(perpendicular);
				if (remaining < 0)
				{
					continue;
				}
				const double denominator = -b + std::sqrt(a * remaining);
				const double step = c / denominator;
				if (step <= end - start)
				{
					return contact(start + step);
				}
			}
			return {};
		}

		// Axis-aligned boxes, similarity spheres and axis-aligned similarity
		// capsules are rounded rectangular cores. Their Minkowski sum is
		// another rounded box, so both separated distance and translation
		// have analytic solutions without grazing GJK iteration error.
		struct RoundedCore
		{
			Point center;
			Point half;
			double radius;
		};

		template <typename Shape>
		std::optional<RoundedCore> roundedCore(const Shape &shape, const Matrix4x4 &matrix)
		{
			if constexpr (std::is_same_v<Shape, CollisionGeometry::Box>)
			{
				const auto box = worldBox(shape, matrix);
				if (!box)
				{
					return std::nullopt;
				}
				return RoundedCore{ConvexContact::times(box->minimum + box->maximum, 0.5), ConvexContact::times(box->maximum - box->minimum, 0.5), 0};
			}
			else
			{
				const auto sphere = worldSphere(CollisionGeometry::Sphere{shape.center, shape.radius}, matrix);
				if (!sphere)
				{
					return std::nullopt;
				}
				Point half{};
				if constexpr (std::is_same_v<Shape, CollisionGeometry::Capsule>)
				{
					unsigned nonzero = 0;
					for (std::size_t axis = 0; axis < 3; ++axis)
					{
						const double coordinate = matrix[1][axis];
						nonzero += coordinate != 0;
						half.data[axis] = std::abs(coordinate) * shape.halfSegmentLength;
					}
					if (nonzero > 1)
					{
						return std::nullopt;
					}
				}
				return RoundedCore{sphere->center, half, sphere->radius};
			}
		}

		Witness nearestCores(const RoundedCore &a, const RoundedCore &b, const Point &translation)
		{
			Witness witness{};
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				const double amin = a.center.data[axis] + translation.data[axis] - a.half.data[axis];
				const double amax = a.center.data[axis] + translation.data[axis] + a.half.data[axis];
				const double bmin = b.center.data[axis] - b.half.data[axis];
				const double bmax = b.center.data[axis] + b.half.data[axis];
				if (amax < bmin)
				{
					witness.moving.data[axis] = amax;
					witness.obstacle.data[axis] = bmin;
				}
				else if (bmax < amin)
				{
					witness.moving.data[axis] = amin;
					witness.obstacle.data[axis] = bmax;
				}
				else
				{
					const double common = ((std::max)(amin, bmin) + (std::min)(amax, bmax)) * 0.5;
					witness.moving.data[axis] = common;
					witness.obstacle.data[axis] = common;
				}
			}
			return witness;
		}

		std::optional<Distance> separatedRoundedDistance(const RoundedCore &a, const RoundedCore &b)
		{
			auto witness = nearestCores(a, b, {});
			const Point offset = witness.moving - witness.obstacle;
			const double length = offset.length();
			const double gap = length - a.radius - b.radius;
			if (gap <= 0)
			{
				return std::nullopt;
			}
			const auto normal = ConvexContact::times(offset, 1 / length);
			witness.moving -= ConvexContact::times(normal, a.radius);
			witness.obstacle += ConvexContact::times(normal, b.radius);
			return Distance{gap, gap, witness, normal, true};
		}

		Result roundedCast(const RoundedCore &a, const RoundedCore &b, const Point &motion)
		{
			const Point half = a.half + b.half;
			auto result = sphereBoxCast({a.center, a.radius + b.radius}, {b.center - half, b.center + half}, motion);
			if (!result.hit() || !result.normal)
			{
				return result;
			}
			const auto normal = *result.normal;
			auto witness = nearestCores(a, b, result.translation);
			// If cores intersect, the minimum translation is through the
			// selected face of their Minkowski box. Use opposed core faces.
			if (witness.moving == witness.obstacle && result.time == 0)
			{
				for (std::size_t axis = 0; axis < 3; ++axis)
				{
					const double direction = normal.data[axis];
					if (direction != 0)
					{
						witness.moving.data[axis] = a.center.data[axis] - direction * a.half.data[axis];
						witness.obstacle.data[axis] = b.center.data[axis] + direction * b.half.data[axis];
					}
				}
			}
			witness.moving -= ConvexContact::times(normal, a.radius);
			witness.obstacle += ConvexContact::times(normal, b.radius);
			result.witness = witness;
			return result;
		}

		Result reverseFrame(Result result, const Point &displacement)
		{
			result.translation = ConvexContact::times(displacement, result.time);
			if (result.witness)
			{
				std::swap(result.witness->moving, result.witness->obstacle);
				result.witness->moving += result.translation;
				result.witness->obstacle += result.translation;
			}
			if (result.normal)
			{
				*result.normal = -*result.normal;
			}
			return result;
		}

		template <typename Shape>
		auto primitiveSupport(const Shape &shape, const Matrix4x4 &matrix)
		{
			return [&](const Point &direction) {
				return ConvexContact::support(shape, matrix, direction);
			};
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

		// Exact closest features of a segment and a triangle. This avoids
		// ill-conditioned simplex reduction at grazing capsule end caps.
		Witness segmentTriangleWitness(const Point &a, const Point &b, const std::array<Point, 3> &triangle)
		{
			using ConvexContact::times;
			Witness best{a, triangle[0]};
			double bestSquared = (a - triangle[0]).dot(a - triangle[0]);
			const auto consider = [&](const Point &moving, const Point &obstacle) {
				const Point delta = moving - obstacle;
				const double squared = delta.dot(delta);
				if (squared < bestSquared)
				{
					bestSquared = squared;
					best = {moving, obstacle};
				}
			};
			const auto project = [](const Point &p, const Point &start, const Point &end) {
				const Point direction = end - start;
				const double squared = direction.dot(direction);
				return start + times(direction, squared == 0 ? 0 : std::clamp((p - start).dot(direction) / squared, 0.0, 1.0));
			};
			const Point normal = (triangle[1] - triangle[0]).cross(triangle[2] - triangle[0]);
			const double normalSquared = normal.dot(normal);
			if (normalSquared > 0)
			{
				const double da = (a - triangle[0]).dot(normal), db = (b - triangle[0]).dot(normal);
				if (((da <= 0 && db >= 0) || (da >= 0 && db <= 0)) && da != db)
				{
					const Point intersection = a + times(b - a, da / (da - db));
					if (MeshContact::inside(intersection, triangle, normal))
					{
						return {intersection, intersection};
					}
				}
				for (const Point &p : {a, b})
				{
					const Point projected = p - times(normal, (p - triangle[0]).dot(normal) / normalSquared);
					if (MeshContact::inside(projected, triangle, normal))
					{
						consider(p, projected);
					}
				}
			}
			const Point u = b - a;
			for (std::size_t i = 0; i < 3; ++i)
			{
				const Point &c = triangle[i], &d = triangle[(i + 1) % 3];
				consider(a, project(a, c, d));
				consider(b, project(b, c, d));
				consider(project(c, a, b), c);
				consider(project(d, a, b), d);
				const Point v = d - c, w = a - c;
				const Point axis = u.cross(v);
				const double denominator = axis.dot(axis);
				if (denominator > 0)
				{
					const double s = v.cross(w).dot(axis) / denominator;
					const double t = u.cross(w).dot(axis) / denominator;
					if (s >= 0 && s <= 1 && t >= 0 && t <= 1)
					{
						consider(a + times(u, s), c + times(v, t));
					}
				}
			}
			return best;
		}

		// For a similarity capsule, squared distance of its moving core to a
		// fixed triangle is convex and differentiable. Its derivative is
		// twice the nearest-pair difference dotted with the displacement.
		// Bracket the minimum and then the first radius crossing. A positive
		// lower bound is required before reporting a miss near tangency.
		std::optional<Result> capsuleTriangleFallback(const CollisionGeometry::Capsule &shape, const Matrix4x4 &matrix, const std::array<Point, 3> &triangle, const Point &motion, double impactTolerance = ContactTolerance)
		{
			using ConvexContact::times;
			const auto sphere = worldSphere(CollisionGeometry::Sphere{shape.center, shape.radius}, matrix);
			if (!sphere)
			{
				return std::nullopt;
			}
			const Point half = times(Point{matrix[1][0], matrix[1][1], matrix[1][2]}, shape.halfSegmentLength);
			const auto sample = [&](double t) {
				const Point center = sphere->center + times(motion, t);
				return segmentTriangleWitness(center - half, center + half, triangle);
			};
			const auto length = [](const Witness &w) {
				return (w.moving - w.obstacle).length();
			};
			const auto derivative = [&](const Witness &w) {
				return (w.moving - w.obstacle).dot(motion);
			};
			const auto contact = [&](double time, Witness witness) {
				Result result;
				result.status = time == 0 ? Status::InitialContact : Status::Impact;
				result.time = time;
				result.translation = times(motion, time);
				result.distance = motion.length() * time;
				const double separation = length(witness);
				if (separation > 0)
				{
					const Point normal = times(witness.moving - witness.obstacle, 1 / separation);
					result.normal = normal;
					witness.moving -= times(normal, sphere->radius);
				}
				result.witness = witness;
				return result;
			};
			const Witness initial = sample(0);
			const double toleranceRadius = sphere->radius + impactTolerance;
			if (length(initial) <= sphere->radius + ContactTolerance)
			{
				return contact(0, initial);
			}
			if (derivative(initial) >= 0)
			{
				return Result{};
			}
			double lo = 0, hi = 1;
			Witness minimum = sample(1);
			if (derivative(minimum) > 0)
			{
				for (int i = 0; i < ::spk::Collision::Constants::CapsuleTriangleBisectionMaxIterations; ++i)
				{
					const double mid = lo + (hi - lo) * 0.5;
					if (mid == lo || mid == hi)
					{
						break;
					}
					const Witness candidate = sample(mid);
					if (derivative(candidate) < 0)
					{
						lo = mid;
					}
					else
					{
						hi = mid;
						minimum = candidate;
					}
				}
			}
			else
			{
				lo = hi;
			}
			const double minimumDistance = length(minimum);
			if (minimumDistance > toleranceRadius)
			{
				// Distance is 1-Lipschitz in the translated position.
				if (minimumDistance - motion.length() * (hi - lo) > toleranceRadius)
				{
					return Result{};
				}
				return Result{.status = Status::NonConvergent};
			}
			const double radius = minimumDistance <= sphere->radius ? sphere->radius : toleranceRadius;
			lo = 0;
			for (int i = 0; i < ::spk::Collision::Constants::CapsuleTriangleBisectionMaxIterations; ++i)
			{
				const double mid = lo + (hi - lo) * 0.5;
				if (mid == lo || mid == hi)
				{
					break;
				}
				const Witness candidate = sample(mid);
				if (length(candidate) <= radius)
				{
					hi = mid;
					minimum = candidate;
				}
				else
				{
					lo = mid;
				}
			}
			return contact(hi, minimum);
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
				return convexCast(triangleSupport(a), triangleSupport(b), motion, true);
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
			double limit = 1;
			bool unresolved = false;
			auto visitor = [&](const std::array<Point, 3> &ta, const std::array<Point, 3> &tb) {
				const auto hit = triangleCast(ta, tb, motion, best.hit() ? best.time : std::numeric_limits<double>::infinity());
				unresolved |= hit.status == Status::NonConvergent;
				if (hit.hit() && (!best.hit() || hit.time < best.time))
				{
					best = hit;
					limit = hit.time;
				}
				return best.hit() && best.time == 0;
			};
			MeshContact::Traversal::sweepPair(MeshContact::Traversal::index(first), 0, ma, MeshContact::Traversal::index(second), 0, mb, motion, limit, visitor);
			if (unresolved && (!best.hit() || best.time > 0))
			{
				return Result{.status = Status::NonConvergent};
			}
			return best;
		}

		// A physics sweep asks for the first blocking triangle, rather than
		// the first touching triangle. A resting capsule may touch several
		// coplanar triangles while still moving freely along their plane.
		Result blockingCapsuleTriangle(const CollisionGeometry::Capsule &shape, const Matrix4x4 &matrix, const WorldSphere &sphere, const Point &half, const std::array<Point, 3> &triangle, const Point &displacement, double tangentialTolerance)
		{
			using ConvexContact::times;
			const double impactTolerance = ::spk::Collision::Constants::GjkDistanceTolerance * (std::max)(1.0, sphere.radius);
			const Point plane = (triangle[1] - triangle[0]).cross(triangle[2] - triangle[0]);
			const double magnitude = plane.length();
			if (magnitude > 0)
			{
				const Point unit = times(plane, 1 / magnitude);
				const double offset = (sphere.center - triangle[0]).dot(unit);
				const Point normal = offset < 0 ? -unit : unit;
				const double clearance = std::abs(offset) - std::abs(half.dot(unit)) - sphere.radius;
				const double advance = normal.dot(displacement);
				if (clearance > ContactTolerance && clearance + advance > ContactTolerance)
				{
					return {};
				}
				// Predicted poses are stored in float matrices. A face impact
				// rounded to that representation can sit slightly inside the
				// plane, beyond the tighter cast convergence tolerance.
				// For nonclosing motion only, use the existing physical contact
				// depth policy: a capsule staying within this band cannot
				// penetrate any feature of this triangle more deeply.
				// New impacts still use the numerical cast tolerance.
				constexpr double contactDepth = ::spk::Collision::Constants::ContactTolerance;
				if (clearance >= -contactDepth && clearance + advance >= -contactDepth && advance >= -tangentialTolerance)
				{
					return {};
				}
				// An actual face hit is the earliest possible intersection with
				// this triangle: the capsule cannot reach its plane any sooner.
				// Do not use the contact band as an impact surface; doing so
				// can select an adjacent triangle edge and tilt the normal.
				if (clearance > ContactTolerance && advance < 0)
				{
					const double faceTime = -clearance / advance;
					if (faceTime <= 1)
					{
						const Point translation = times(displacement, faceTime);
						const Point center = sphere.center + translation;
						// Try the nearest core endpoint first. If it projects
						// inside the face, no segment/edge search is needed.
						const Point core = center - times(half, half.dot(normal) >= 0 ? 1 : -1);
						const Point projected = core - times(normal, sphere.radius);
						if (MeshContact::inside(projected, triangle, plane))
						{
							return Result{.status = Status::Impact, .time = faceTime, .distance = displacement.length() * faceTime, .translation = translation, .witness = Witness{projected, projected}, .normal = normal};
						}
						auto witness = segmentTriangleWitness(center - half, center + half, triangle);
						const Point offsetAtImpact = witness.moving - witness.obstacle;
						if ((offsetAtImpact - times(normal, sphere.radius)).length() <= impactTolerance)
						{
							witness.moving -= times(normal, sphere.radius);
							return Result{.status = Status::Impact, .time = faceTime, .distance = displacement.length() * faceTime, .translation = translation, .witness = witness, .normal = normal};
						}
					}
				}
			}

			// Closest points on the capsule's segment and the triangle give
			// the exact distance for similarity capsules. Advance using a
			// supporting-plane lower bound instead of repeated GJK solves.
			const double speed = displacement.length();
			double time = 0;
			for (int iteration = 0; iteration < ::spk::Collision::Constants::LinearShapeCastMaxIterations; ++iteration)
			{
				const Point translation = times(displacement, time);
				const Point center = sphere.center + translation;
				const Point first = center - half, second = center + half;
				auto witness = segmentTriangleWitness(first, second, triangle);
				const Point offset = witness.moving - witness.obstacle;
				const double distance = offset.length();
				if (distance <= sphere.radius + (time == 0 ? ContactTolerance : impactTolerance))
				{
					Result hit;
					hit.status = time == 0 ? Status::InitialContact : Status::Impact;
					hit.time = time;
					hit.translation = translation;
					hit.distance = speed * time;
					if (distance > 0)
					{
						const Point normal = times(offset, 1 / distance);
						if (time == 0 && normal.dot(displacement) >= -tangentialTolerance)
						{
							return {};
						}
						hit.normal = normal;
						witness.moving -= times(normal, sphere.radius);
					}
					hit.witness = witness;
					return hit;
				}
				const Point normal = times(offset, 1 / distance);
				const Point &origin = triangle[0];
				const double coreSupport = (std::min)((first - origin).dot(normal), (second - origin).dot(normal));
				const double triangleSupport = (std::max)({0.0, (triangle[1] - origin).dot(normal), (triangle[2] - origin).dot(normal)});
				const double lower = coreSupport - triangleSupport - sphere.radius;
				const double safety = impactTolerance * ::spk::Collision::Constants::ShapeCastSafetyFraction;
				if (lower <= safety)
				{
					break;
				}
				const double closing = -normal.dot(displacement);
				if (closing <= 0)
				{
					return {};
				}
				const double next = time + (lower - safety) / closing;
				if (next > 1)
				{
					return {};
				}
				if (!std::isfinite(next) || next <= time)
				{
					break;
				}
				time = next;
			}
			// Retain the existing bracketed exact-distance fallback for
			// numerically difficult grazing contacts; never assume a miss.
			auto hit = capsuleTriangleFallback(shape, matrix, triangle, displacement, impactTolerance).value_or(Result{.status = Status::NonConvergent});
			if (hit.status == Status::InitialContact && hit.normal && hit.normal->dot(displacement) >= -tangentialTolerance)
			{
				return {};
			}
			return hit;
		}

		template <typename Shape>
		Result primitiveMesh(const Shape &shape, const Matrix4x4 &matrix, const Geometry::Mesh &mesh, const Matrix4x4 &meshMatrix, const Point &displacement, const Geometry::AxisAlignedBox &swept, std::optional<double> tangentialTolerance = std::nullopt)
		{
			Result best;
			if (mesh.empty())
			{
				return best;
			}
			const auto prepared = MeshContact::prepare(mesh);
			std::optional<WorldSphere> capsule;
			Point half{};
			if constexpr (std::is_same_v<Shape, CollisionGeometry::Capsule>)
			{
				if (tangentialTolerance)
				{
					capsule = worldSphere(CollisionGeometry::Sphere{shape.center, shape.radius}, matrix);
					half = ConvexContact::times(Point{matrix[1][0], matrix[1][1], matrix[1][2]}, shape.halfSegmentLength);
				}
			}
			bool unresolved = false;
			auto visitor = [&](const std::array<Point, 3> &triangle) {
				Result hit;
				if constexpr (std::is_same_v<Shape, CollisionGeometry::Capsule>)
				{
					if (capsule)
					{
						hit = blockingCapsuleTriangle(shape, matrix, *capsule, half, triangle, displacement, *tangentialTolerance);
					}
					else
					{
						hit = convexCast(primitiveSupport(shape, matrix), triangleSupport(triangle), displacement, true);
						if (hit.status == Status::NonConvergent)
						{
							const auto fallback = capsuleTriangleFallback(shape, matrix, triangle, displacement);
							if (fallback)
							{
								hit = *fallback;
							}
						}
					}
				}
				else
				{
					hit = convexCast(primitiveSupport(shape, matrix), triangleSupport(triangle), displacement, true);
				}
				unresolved |= hit.status == Status::NonConvergent;
				if (hit.hit() && (!best.hit() || hit.time < best.time))
				{
					best = hit;
				}
				return best.hit() && best.time == 0;
			};
			MeshContact::Traversal::query(MeshContact::Traversal::index(prepared), 0, meshMatrix, swept, visitor);
			if (unresolved && (!best.hit() || best.time > 0))
			{
				return Result{.status = Status::NonConvergent};
			}
			return best;
		}
	}

	std::optional<Result> tryBlockingCapsuleMeshCast(const CollisionGeometry::Shape &moving, const Matrix4x4 &movingTransform, const CollisionGeometry::Shape &obstacle, const Matrix4x4 &obstacleTransform, const Point &displacement, const Geometry::AxisAlignedBox &movingBounds, const Geometry::AxisAlignedBox &obstacleBounds, double tangentialTolerance)
	{
		const auto *capsule = std::get_if<CollisionGeometry::Capsule>(&moving);
		const auto *mesh = std::get_if<Geometry::Mesh>(&obstacle);
		if (capsule == nullptr || mesh == nullptr || !worldSphere(CollisionGeometry::Sphere{capsule->center, capsule->radius}, movingTransform))
		{
			return std::nullopt;
		}
		const auto swept = sweptBounds(movingBounds, displacement);
		if (!swept.overlaps(obstacleBounds))
		{
			return Result{};
		}
		return primitiveMesh(*capsule, movingTransform, *mesh, obstacleTransform, displacement, swept, tangentialTolerance);
	}

	std::optional<Result> tryInitialSphereContact(const CollisionGeometry::Shape &a, const Matrix4x4 &ma, const CollisionGeometry::Shape &b, const Matrix4x4 &mb)
	{
		const auto *sa = std::get_if<CollisionGeometry::Sphere>(&a);
		const auto *sb = std::get_if<CollisionGeometry::Sphere>(&b);
		if (sa == nullptr || sb == nullptr || !PrimitiveBounds::finite(sa->center) || !PrimitiveBounds::finite(sb->center) || !std::isfinite(sa->radius) || !std::isfinite(sb->radius) || sa->radius < 0 || sb->radius < 0)
		{
			return std::nullopt;
		}
		const auto wa = worldSphere(*sa, ma);
		const auto wb = worldSphere(*sb, mb);
		if (!wa || !wb)
		{
			return std::nullopt;
		}
		const auto result = sphereCast(*wa, *wb, {});
		if (result.status != Status::InitialOverlap && result.status != Status::InitialContact)
		{
			return std::nullopt;
		}
		validateTransform(ma);
		validateTransform(mb);
		return result;
	}

	Geometry::AxisAlignedBox bounds(const CollisionGeometry::Shape &shape, const Matrix4x4 &matrix)
	{
		validateTransform(matrix);
		const auto visitShape = [&](const auto &value) -> Geometry::AxisAlignedBox {
			using T = std::decay_t<decltype(value)>;
			if constexpr (std::is_same_v<T, Geometry::Mesh>)
			{
				return MeshContact::worldBounds(value.bounds(), matrix);
			}
			else
			{
				if (!PrimitiveBounds::finite(value.center))
				{
					throw std::invalid_argument("Shape center must be finite");
				}
				if constexpr (std::is_same_v<T, CollisionGeometry::Box>)
				{
					if (!PrimitiveBounds::finite(value.size) || value.size.x < 0 || value.size.y < 0 || value.size.z < 0)
					{
						throw std::invalid_argument("Box size must be finite and nonnegative");
					}
					return PrimitiveBounds::box(matrix, value.center, value.size);
				}
				else
				{
					if (!std::isfinite(value.radius) || value.radius < 0)
					{
						throw std::invalid_argument("Radius must be finite and nonnegative");
					}
					if constexpr (std::is_same_v<T, CollisionGeometry::Sphere>)
					{
						return PrimitiveBounds::sphere(matrix, value.center, value.radius);
					}
					else
					{
						if (!std::isfinite(value.halfSegmentLength) || value.halfSegmentLength < 0)
						{
							throw std::invalid_argument("Capsule length must be finite and nonnegative");
						}
						return PrimitiveBounds::capsule(matrix, value.center, value.radius, value.halfSegmentLength);
					}
				}
			}
		};
		return std::visit(visitShape, shape);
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

	std::optional<Distance> distance(const CollisionGeometry::Shape &moving, const Matrix4x4 &movingTransform, const CollisionGeometry::Shape &obstacle, const Matrix4x4 &obstacleTransform)
	{
		(void)bounds(moving, movingTransform);
		(void)bounds(obstacle, obstacleTransform);
		const auto visitShapes = [&](const auto &a, const auto &b) -> std::optional<Distance> {
			using A = std::decay_t<decltype(a)>;
			using B = std::decay_t<decltype(b)>;
			if constexpr (std::is_same_v<A, Geometry::Mesh> || std::is_same_v<B, Geometry::Mesh>)
			{
				return std::nullopt;
			}
			else
			{
				const auto first = roundedCore(a, movingTransform);
				const auto second = roundedCore(b, obstacleTransform);
				if (first && second)
				{
					const auto exact = separatedRoundedDistance(*first, *second);
					if (exact)
					{
						return exact;
					}
				}
				return convexDistance(primitiveSupport(a, movingTransform), primitiveSupport(b, obstacleTransform), {});
			}
		};
		return std::visit(visitShapes, moving, obstacle);
	}

	Result cast(const CollisionGeometry::Shape &moving, const Matrix4x4 &movingTransform, const CollisionGeometry::Shape &obstacle, const Matrix4x4 &obstacleTransform, const Point &displacement)
	{
		const auto aBounds = bounds(moving, movingTransform);
		const auto bBounds = bounds(obstacle, obstacleTransform);
		const auto swept = sweptBounds(aBounds, displacement);
		if (!swept.overlaps(bBounds))
		{
			return {};
		}
		const auto visitShapes = [&](const auto &a, const auto &b) -> Result {
			using A = std::decay_t<decltype(a)>;
			using B = std::decay_t<decltype(b)>;
			if constexpr (std::is_same_v<A, Geometry::Mesh> && std::is_same_v<B, Geometry::Mesh>)
			{
				return meshMesh(a, movingTransform, b, obstacleTransform, displacement);
			}
			else if constexpr (std::is_same_v<B, Geometry::Mesh>)
			{
				return primitiveMesh(a, movingTransform, b, obstacleTransform, displacement, swept);
			}
			else if constexpr (std::is_same_v<A, Geometry::Mesh>)
			{
				return reverseFrame(primitiveMesh(b, obstacleTransform, a, movingTransform, -displacement, sweptBounds(bBounds, -displacement)), displacement);
			}
			else
			{
				if constexpr (std::is_same_v<A, CollisionGeometry::Sphere> && std::is_same_v<B, CollisionGeometry::Sphere>)
				{
					const auto wa = worldSphere(a, movingTransform);
					const auto wb = worldSphere(b, obstacleTransform);
					if (wa && wb)
					{
						return sphereCast(*wa, *wb, displacement);
					}
				}
				if constexpr (std::is_same_v<A, CollisionGeometry::Sphere> && std::is_same_v<B, CollisionGeometry::Box>)
				{
					const auto sphere = worldSphere(a, movingTransform);
					const auto box = worldBox(b, obstacleTransform);
					if (sphere && box)
					{
						return sphereBoxCast(*sphere, *box, displacement);
					}
				}
				if constexpr (std::is_same_v<A, CollisionGeometry::Box> && std::is_same_v<B, CollisionGeometry::Sphere>)
				{
					const auto sphere = worldSphere(b, obstacleTransform);
					const auto box = worldBox(a, movingTransform);
					if (sphere && box)
					{
						return reverseFrame(sphereBoxCast(*sphere, *box, -displacement), displacement);
					}
				}
				if constexpr (std::is_same_v<A, CollisionGeometry::Capsule> || std::is_same_v<B, CollisionGeometry::Capsule>)
				{
					const auto first = roundedCore(a, movingTransform);
					const auto second = roundedCore(b, obstacleTransform);
					if (first && second)
					{
						return roundedCast(*first, *second, displacement);
					}
				}
				return convexCast(primitiveSupport(a, movingTransform), primitiveSupport(b, obstacleTransform), displacement);
			}
		};
		return std::visit(visitShapes, moving, obstacle);
	}
}
