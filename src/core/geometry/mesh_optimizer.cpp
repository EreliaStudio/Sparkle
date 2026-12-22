#include "core/geometry/geometric_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace spk::Geometry
{
	namespace
	{
		class MeshOptimizer
		{
		public:
			[[nodiscard]] static Mesh optimize(const spk::Mesh<Vector3> &source);
		};

		using Index = Mesh::Index;
		using Triangle = std::array<Index, 3>;
		using Integer = std::int64_t;
		using Point = std::array<Integer, 3>;
		using Plane = std::array<Integer, 4>;
		using Edge = std::pair<Index, Index>;

		struct EdgeUse
		{
			std::size_t triangle;
			Index from;
			Index to;
		};

		using Edges = std::map<Edge, std::vector<EdgeUse>>;

		[[nodiscard]] Point subtract(const Point &a, const Point &b)
		{
			return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
		}

		[[nodiscard]] Point cross(const Point &a, const Point &b)
		{
			return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
		}

		[[nodiscard]] Integer dot(const Point &a, const Point &b)
		{
			return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		}

		[[nodiscard]] std::optional<Point> exactPoint(const Vector3 &position, double scale)
		{
			Point point{};
			const std::array values{position.x, position.y, position.z};
			for (std::size_t i = 0; i < 3; ++i)
			{
				const double value = static_cast<double>(values[i]) * scale;
				if (std::trunc(value) != value || std::abs(value) >= 524288.0)
				{
					return std::nullopt;
				}
				point[i] = static_cast<Integer>(value);
			}
			return point;
		}

		[[nodiscard]] Triangle canonical(Triangle triangle)
		{
			std::rotate(triangle.begin(), std::min_element(triangle.begin(), triangle.end()), triangle.end());
			return triangle;
		}

		[[nodiscard]] Edge edgeKey(Index a, Index b)
		{
			return {(std::min)(a, b), (std::max)(a, b)};
		}

		[[nodiscard]] bool opposite(const std::vector<EdgeUse> &uses)
		{
			return uses.size() == 2 && uses[0].from == uses[1].to && uses[0].to == uses[1].from;
		}

		[[nodiscard]] std::optional<std::vector<Index>> boundary(const std::vector<std::size_t> &component, const std::vector<Triangle> &triangles, const Edges &edges)
		{
			std::map<Index, Index> next;
			std::set<Index> incoming;
			for (const auto id : component)
			{
				const auto &triangle = triangles[id];
				for (std::size_t i = 0; i < 3; ++i)
				{
					const auto a = triangle[i];
					const auto b = triangle[(i + 1) % 3];
					const auto &uses = edges.at(edgeKey(a, b));
					if (opposite(uses))
					{
						continue;
					}
					if (uses.size() != 1 || !next.emplace(a, b).second || !incoming.insert(b).second)
					{
						return std::nullopt;
					}
				}
			}
			if (next.size() < 3)
			{
				return std::nullopt;
			}
			std::vector<Index> loop;
			const auto start = next.begin()->first;
			auto current = start;
			do
			{
				const auto found = next.find(current);
				if (found == next.end() || loop.size() == next.size())
				{
					return std::nullopt;
				}
				loop.push_back(current);
				current = found->second;
			} while (current != start);
			if (loop.size() != next.size())
			{
				return std::nullopt;
			}
			return loop;
		}

		[[nodiscard]] std::optional<std::vector<Index>> convexBoundary(const std::vector<Index> &loop, const std::vector<std::optional<Point>> &points, const Plane &plane)
		{
			const Point normal{plane[0], plane[1], plane[2]};
			std::size_t axis = 0;
			for (std::size_t i = 1; i < 3; ++i)
			{
				if (std::abs(normal[i]) > std::abs(normal[axis]))
				{
					axis = i;
				}
			}
			const auto u = (axis + 1) % 3;
			const auto v = (axis + 2) % 3;
			const auto turn = [&](Index a, Index b, Index c) {
				const auto ab = subtract(*points[b], *points[a]);
				const auto ac = subtract(*points[c], *points[a]);
				return ab[u] * ac[v] - ab[v] * ac[u];
			};
			std::vector<Index> corners;
			for (std::size_t i = 0; i < loop.size(); ++i)
			{
				const auto a = loop[(i + loop.size() - 1) % loop.size()];
				const auto b = loop[i];
				const auto c = loop[(i + 1) % loop.size()];
				const auto orientation = turn(a, b, c);
				if (orientation == 0)
				{
					if (dot(subtract(*points[b], *points[a]), subtract(*points[b], *points[c])) > 0)
					{
						return std::nullopt;
					}
				}
				else
				{
					corners.push_back(b);
				}
			}
			if (corners.size() < 3)
			{
				return std::nullopt;
			}

			// Compare the complete oriented boundary to its convex hull, not merely
			// the local turn signs (which would also accept self-intersecting stars).
			auto sorted = corners;
			std::sort(sorted.begin(), sorted.end(), [&](Index a, Index b) {
				const auto &pa = *points[a];
				const auto &pb = *points[b];
				return std::pair{pa[u], pa[v]} < std::pair{pb[u], pb[v]};
			});
			std::vector<Index> hull;
			const auto append = [&](Index id, std::size_t floor) {
				while (hull.size() >= floor + 2 && turn(hull[hull.size() - 2], hull.back(), id) <= 0)
				{
					hull.pop_back();
				}
				hull.push_back(id);
			};
			for (const auto id : sorted)
			{
				append(id, 0);
			}
			const auto lowerSize = hull.size();
			for (auto it = sorted.rbegin() + 1; it != sorted.rend(); ++it)
			{
				append(*it, lowerSize - 1);
			}
			hull.pop_back();
			if (normal[axis] < 0)
			{
				std::reverse(hull.begin(), hull.end());
			}
			std::rotate(hull.begin(), std::min_element(hull.begin(), hull.end()), hull.end());
			std::rotate(corners.begin(), std::min_element(corners.begin(), corners.end()), corners.end());
			if (hull != corners)
			{
				return std::nullopt;
			}
			return corners;
		}

		void simplifyPlane(const Plane &plane, const std::vector<std::size_t> &ids, const std::vector<Triangle> &triangles, const std::vector<std::optional<Point>> &points, std::vector<bool> &removed, std::vector<Triangle> &replacement)
		{
			Edges edges;
			for (const auto id : ids)
			{
				const auto &triangle = triangles[id];
				for (std::size_t i = 0; i < 3; ++i)
				{
					const auto a = triangle[i];
					const auto b = triangle[(i + 1) % 3];
					edges[edgeKey(a, b)].push_back({id, a, b});
				}
			}
			std::set<std::size_t> visited;
			for (const auto id : ids)
			{
				if (!visited.insert(id).second)
				{
					continue;
				}
				std::vector<std::size_t> component{id};
				for (std::size_t cursor = 0; cursor < component.size(); ++cursor)
				{
					const auto &triangle = triangles[component[cursor]];
					for (std::size_t i = 0; i < 3; ++i)
					{
						const auto &uses = edges.at(edgeKey(triangle[i], triangle[(i + 1) % 3]));
						if (opposite(uses))
						{
							const auto other = uses[0].triangle == component[cursor] ? uses[1].triangle : uses[0].triangle;
							if (visited.insert(other).second)
							{
								component.push_back(other);
							}
						}
					}
				}
				if (component.size() <= 1)
				{
					continue;
				}
				const auto loop = boundary(component, triangles, edges);
				if (!loop)
				{
					continue;
				}
				const auto corners = convexBoundary(*loop, points, plane);
				if (!corners || corners->size() - 2 >= component.size())
				{
					continue;
				}
				for (const auto member : component)
				{
					removed[member] = true;
				}
				for (std::size_t i = 1; i + 1 < corners->size(); ++i)
				{
					replacement.push_back({(*corners)[0], (*corners)[i], (*corners)[i + 1]});
				}
			}
		}

		Mesh MeshOptimizer::optimize(const spk::Mesh<Vector3> &source)
		{
			const auto vertices = source.vertices();
			const auto indices = source.indices();
			if (indices.size() % 3 != 0)
			{
				throw std::invalid_argument("MeshOptimizer requires triangle indices");
			}

			std::map<std::array<float, 3>, Index> unique;
			std::vector<Vector3> positions;
			std::vector<Index> remap;
			double maximum = 0;
			for (const auto &position : vertices)
			{
				if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
				{
					throw std::invalid_argument("MeshOptimizer requires finite positions");
				}
				const auto [it, inserted] = unique.try_emplace({position.x, position.y, position.z}, static_cast<Index>(positions.size()));
				if (inserted)
				{
					positions.push_back(position);
					maximum = (std::max)({maximum, std::abs(static_cast<double>(position.x)), std::abs(static_cast<double>(position.y)), std::abs(static_cast<double>(position.z))});
				}
				remap.push_back(it->second);
			}

			// Exact dyadic lattice, selected from the mesh's magnitude. No rounding.
			// At most 19 magnitude bits ensure cross and dot products fit int64.
			const double scale = maximum == 0 ? 1.0 : std::ldexp(1.0, 18 - std::ilogb(maximum));
			std::vector<std::optional<Point>> points;
			points.reserve(positions.size());
			for (const auto &position : positions)
			{
				points.push_back(exactPoint(position, scale));
			}

			std::set<Triangle> seen;
			std::vector<Triangle> triangles;
			std::map<Plane, std::vector<std::size_t>> planes;
			for (std::size_t i = 0; i < indices.size(); i += 3)
			{
				if (indices[i] >= remap.size() || indices[i + 1] >= remap.size() || indices[i + 2] >= remap.size())
				{
					throw std::invalid_argument("MeshOptimizer vertex index out of range");
				}
				const auto triangle = canonical({remap[indices[i]], remap[indices[i + 1]], remap[indices[i + 2]]});
				const auto a = triangle[0];
				const auto b = triangle[1];
				const auto c = triangle[2];
				if (a == b || b == c || c == a || !seen.insert(triangle).second)
				{
					continue;
				}
				if (points[a] && points[b] && points[c])
				{
					auto normal = cross(subtract(*points[b], *points[a]), subtract(*points[c], *points[a]));
					const auto divisor = std::gcd(std::gcd(normal[0], normal[1]), normal[2]);
					if (divisor == 0)
					{
						continue;
					}
					for (auto &value : normal)
					{
						value /= divisor;
					}
					const Plane plane{normal[0], normal[1], normal[2], dot(normal, *points[a])};
					planes[plane].push_back(triangles.size());
				}
				triangles.push_back(triangle);
			}

			std::vector<bool> removed(triangles.size(), false);
			std::vector<Triangle> replacement;
			for (const auto &[plane, ids] : planes)
			{
				if (ids.size() > 1)
				{
					simplifyPlane(plane, ids, triangles, points, removed, replacement);
				}
			}

			Mesh::Builder builder;
			std::vector<std::optional<Index>> outputIndices(positions.size());
			const auto emit = [&](const Triangle &triangle) {
				for (const auto id : triangle)
				{
					auto &output = outputIndices[id];
					if (!output)
					{
						output = builder.addVertex(positions[id]);
					}
					builder.addIndex(*output);
				}
			};
			for (std::size_t i = 0; i < triangles.size(); ++i)
			{
				if (!removed[i])
				{
					emit(triangles[i]);
				}
			}
			for (const auto &triangle : replacement)
			{
				emit(triangle);
			}
			return std::move(builder).build();
		}
	}

	Mesh Mesh::optimizedFrom(const spk::Mesh<Vector3> &source)
	{
		return MeshOptimizer::optimize(source);
	}
}
