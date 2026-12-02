#include "mesh_contact.hpp"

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

		Triangle transform(const Tree::Triangle &triangle, const Matrix4x4 &m)
		{
			return {transform(m, D(triangle[0])), transform(m, D(triangle[1])), transform(m, D(triangle[2]))};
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
			const double tolerance = 1e-10 * scale;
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
				const double tolerance = 1e-12 * (std::max)({std::abs(a), std::abs(b), std::abs(c), radius});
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
		bool trianglePrimitive(const Triangle &triangle, const TShape &shape, const Matrix4x4 &m)
		{
			const D x{m[0][0], m[0][1], m[0][2]}, y{m[1][0], m[1][1], m[1][2]}, z{m[2][0], m[2][1], m[2][2]};
			const D yz = y.cross(z), zx = z.cross(x), xy = x.cross(y);
			const double determinant = x.dot(yz);
			// A collapsed or ill-conditioned primitive uses its affine support instead of an inverse.
			if (std::abs(determinant) <= 1e-12 * x.length() * y.length() * z.length())
			{
				return ConvexContact::intersects([&](const D &direction) {
					const auto p = std::max_element(triangle.begin(), triangle.end(), [&](const D &a, const D &b) {
						return a.dot(direction) < b.dot(direction);
					});
					return *p - ConvexContact::support(shape, m, -direction);
				});
			}
			const D center = transform(m, D(shape.center));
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
				const double tolerance = 1e-12 * (std::max)(radius * radius, distance);
				return distance <= radius * radius + tolerance;
			}
		}
	}

	bool hasGeometry(const CollisionGeometry::Shape &shape) noexcept
	{
		const auto *mesh = std::get_if<Geometry::Mesh>(&shape);
		return mesh == nullptr || mesh->indexCount() != 0;
	}

	Geometry::AxisAlignedBox worldBounds(const Geometry::AxisAlignedBox &box, const Matrix4x4 &matrix)
	{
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
		static bool visitLeaf(const Tree &tree, std::size_t index, const Matrix4x4 &matrix, TVisitor &&visitor)
		{
			const auto &data = *tree._data;
			const bool direct = data.nodes.empty();
			const std::size_t first = direct ? 0 : data.nodes[index].first;
			const std::size_t count = direct ? tree.triangleCount() : data.nodes[index].count;
			for (std::size_t i = first; i < first + count; ++i)
			{
				const auto triangle = tree.triangle(direct ? i : data.order[i]);
				const D a(triangle[0]), b(triangle[1]), c(triangle[2]);
				const auto normal = (b - a).cross(c - a);
				if (normal.dot(normal) != 0 && visitor(transform(triangle, matrix)))
				{
					return true;
				}
			}
			return false;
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

		static bool pair(const Tree &a, std::size_t ia, const Matrix4x4 &ma, const Tree &b, std::size_t ib, const Matrix4x4 &mb)
		{
			const auto ba = bounds(a, ia, ma), bb = bounds(b, ib, mb);
			if (!ba.overlaps(bb))
			{
				return false;
			}
			const bool splitA = branch(a, ia), splitB = branch(b, ib);
			if (splitA && (!splitB || ba.surfaceArea() >= bb.surfaceArea()))
			{
				return pair(a, ia + 1, ma, b, ib, mb) || pair(a, a._data->nodes[ia].first, ma, b, ib, mb);
			}
			if (splitB)
			{
				return pair(a, ia, ma, b, ib + 1, mb) || pair(a, ia, ma, b, b._data->nodes[ib].first, mb);
			}
			return visitLeaf(a, ia, ma, [&](const Triangle &ta) {
				const auto box = triangleBounds(ta);
				if (!box.overlaps(bb))
				{
					return false;
				}
				return visitLeaf(b, ib, mb, [&](const Triangle &tb) {
					return box.overlaps(triangleBounds(tb)) && trianglesIntersect(ta, tb);
				});
			});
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

	bool intersects(const CollisionGeometry::Shape &a, const Matrix4x4 &ma, const Bounds &ba, const CollisionGeometry::Shape &b, const Matrix4x4 &mb, const Bounds &bb)
	{
		const auto visitShapes = [&](const auto &sa, const auto &sb) {
			using A = std::decay_t<decltype(sa)>;
			using B = std::decay_t<decltype(sb)>;
			if constexpr (std::is_same_v<A, Geometry::Mesh> && std::is_same_v<B, Geometry::Mesh>)
			{
				return sa.indexCount() && sb.indexCount() && Traversal::pair(Traversal::index(sa), 0, ma, Traversal::index(sb), 0, mb);
			}
			else if constexpr (std::is_same_v<A, Geometry::Mesh>)
			{
				auto visitor = [&](const Triangle &triangle) {
					return trianglePrimitive(triangle, sb, mb);
				};
				return sa.indexCount() && Traversal::query(Traversal::index(sa), 0, ma, bb, visitor);
			}
			else if constexpr (std::is_same_v<B, Geometry::Mesh>)
			{
				auto visitor = [&](const Triangle &triangle) {
					return trianglePrimitive(triangle, sa, ma);
				};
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

		template <typename Shape>
		auto primitiveSupport(const Shape &shape, const Matrix4x4 &matrix)
		{
			return [&](const Point &direction) {
				return ConvexContact::support(shape, matrix, direction);
			};
		}

		template <typename Shape>
		Result primitiveMesh(const Shape &shape, const Matrix4x4 &matrix, const Geometry::Mesh &mesh, const Matrix4x4 &meshMatrix, const Point &displacement, const Geometry::AxisAlignedBox &swept)
		{
			Result best;
			if (mesh.empty())
			{
				return best;
			}
			const auto prepared = MeshContact::prepare(mesh);
			bool unresolved = false;
			auto visitor = [&](const std::array<Point, 3> &triangle) {
				const auto triangleSupport = [&](const Point &direction) {
					return *std::max_element(triangle.begin(), triangle.end(), [&](const Point &a, const Point &b) {
						return a.dot(direction) < b.dot(direction);
					});
				};
				const auto hit = convexCast(primitiveSupport(shape, matrix), triangleSupport, displacement);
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
				return Result{.status = Status::Unsupported};
			}
			else if constexpr (std::is_same_v<B, Geometry::Mesh>)
			{
				return primitiveMesh(a, movingTransform, b, obstacleTransform, displacement, swept);
			}
			else if constexpr (std::is_same_v<A, Geometry::Mesh>)
			{
				auto result = primitiveMesh(b, obstacleTransform, a, movingTransform, -displacement, sweptBounds(bBounds, -displacement));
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
				return convexCast(primitiveSupport(a, movingTransform), primitiveSupport(b, obstacleTransform), displacement);
			}
		};
		return std::visit(visitShapes, moving, obstacle);
	}
}
