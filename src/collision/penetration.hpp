#pragma once

#include <vector>

#include "collision/constants.hpp"
#include "collision/shape_cast.hpp"
#include "convex_contact.hpp"

namespace spk::ShapeCasting
{
	namespace Penetration
	{
		inline constexpr double Tolerance = ::spk::Collision::Constants::EpaConvergenceTolerance;

		struct Seed
		{
			std::array<Witness, 4> vertices{};
			std::size_t count = 0;
		};

		struct Vertex
		{
			Witness witness;
			Point point;
		};

		struct Face
		{
			std::array<std::size_t, 3> indices;
			Point normal;
			double distance;
		};

		inline std::optional<Face> face(const std::vector<Vertex> &vertices, std::size_t a, std::size_t b, std::size_t c)
		{
			using ConvexContact::times;
			const auto &p = vertices[a].point;
			auto normal = (vertices[b].point - p).cross(vertices[c].point - p);
			const double length = normal.length();
			if (length == 0 || !std::isfinite(length))
			{
				return std::nullopt;
			}
			normal = times(normal, 1 / length);
			double distance = normal.dot(p);
			if (distance < 0)
			{
				std::swap(b, c);
				normal = -normal;
				distance = -distance;
			}
			return Face{{a, b, c}, normal, distance};
		}

		// Strict containment is required: a GJK segment/triangle at the
		// origin is not by itself proof of volumetric penetration.
		inline bool contains(const Point &a, const Point &b, const Point &c, const Point &d)
		{
			const Point x = b - a, y = c - a, z = d - a;
			const double determinant = x.dot(y.cross(z));
			if (determinant == 0 || !std::isfinite(determinant))
			{
				return false;
			}
			const double u = (-a).dot(y.cross(z)) / determinant;
			const double v = x.dot((-a).cross(z)) / determinant;
			const double w = x.dot(y.cross(-a)) / determinant;
			return u > ::spk::Collision::Constants::EpaBarycentricTolerance && v > ::spk::Collision::Constants::EpaBarycentricTolerance && w > ::spk::Collision::Constants::EpaBarycentricTolerance && u + v + w < 1 - ::spk::Collision::Constants::EpaBarycentricTolerance;
		}

		template <typename A, typename B>
		Result solve(const A &a, const B &b, const Witness &contact, const Point &hint, const Seed &seed)
		{
			using ConvexContact::times;
			Result result{.status = Status::NonConvergent};
			std::vector<Vertex> samples;
			samples.reserve(::spk::Collision::Constants::EpaInitialSampleCapacity);
			const auto support = [&](const Point &direction) {
				const Witness witness{a(direction), b(-direction)};
				return Vertex{witness, witness.moving - witness.obstacle};
			};
			const auto add = [&](const Vertex &vertex) {
				const auto equal = [&](const Vertex &existing) {
					return existing.point == vertex.point;
				};
				if (std::none_of(samples.begin(), samples.end(), equal))
				{
					samples.push_back(vertex);
				}
			};
			for (std::size_t i = 0; i < seed.count; ++i)
			{
				const auto &witness = seed.vertices[i];
				add({witness, witness.moving - witness.obstacle});
			}
			const auto sample = [&](const Point &direction) {
				const double length = direction.length();
				if (length == 0)
				{
					return false;
				}
				const auto normal = times(direction, 1 / length);
				const auto vertex = support(normal);
				if (vertex.point.dot(normal) <= Tolerance)
				{
					result.status = Status::InitialContact;
					result.normal = -normal;
					result.witness = contact;
					result.penetrationDepth = 0;
					return true;
				}
				add(vertex);
				return false;
			};
			if (sample(hint) || sample(-hint))
			{
				return result;
			}
			// A nearly touching affine shape can have an oblique support
			// plane not represented by the fixed world-axis sample set.
			for (std::size_t i = 0; i < seed.count; ++i)
			{
				for (std::size_t j = i + 1; j < seed.count; ++j)
				{
					const Point edge = (seed.vertices[j].moving - seed.vertices[j].obstacle) - (seed.vertices[i].moving - seed.vertices[i].obstacle);
					for (const Point &axis : std::array<Point, 3>{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}})
					{
						const Point normal = edge.cross(axis);
						if (sample(normal) || sample(-normal))
						{
							return result;
						}
					}
					for (std::size_t k = j + 1; k < seed.count; ++k)
					{
						const Point other = (seed.vertices[k].moving - seed.vertices[k].obstacle) - (seed.vertices[i].moving - seed.vertices[i].obstacle);
						const Point normal = edge.cross(other);
						if (sample(normal) || sample(-normal))
						{
							return result;
						}
					}
				}
			}
			for (int x = -1; x <= 1; ++x)
			{
				for (int y = -1; y <= 1; ++y)
				{
					for (int z = -1; z <= 1; ++z)
					{
						if (sample({static_cast<double>(x), static_cast<double>(y), static_cast<double>(z)}))
						{
							return result;
						}
					}
				}
			}
			std::vector<Vertex> vertices;
			vertices.reserve(::spk::Collision::Constants::EpaInitialVertexCapacity);
			for (std::size_t i = 0; i < samples.size() && vertices.empty(); ++i)
			{
				for (std::size_t j = i + 1; j < samples.size() && vertices.empty(); ++j)
				{
					for (std::size_t k = j + 1; k < samples.size() && vertices.empty(); ++k)
					{
						for (std::size_t l = k + 1; l < samples.size(); ++l)
						{
							if (contains(samples[i].point, samples[j].point, samples[k].point, samples[l].point))
							{
								vertices = {samples[i], samples[j], samples[k], samples[l]};
								break;
							}
						}
					}
				}
			}
			if (vertices.empty())
			{
				return result;
			}
			std::vector<Face> faces;
			faces.reserve(::spk::Collision::Constants::EpaInitialFaceCapacity);
			for (const auto &indices : std::array<std::array<std::size_t, 3>, 4>{{{0, 1, 2}, {0, 3, 1}, {0, 2, 3}, {1, 3, 2}}})
			{
				const auto initial = face(vertices, indices[0], indices[1], indices[2]);
				if (!initial)
				{
					return result;
				}
				faces.push_back(*initial);
			}
			std::vector<std::pair<std::size_t, std::size_t>> horizon;
			for (int iteration = 0; iteration < ::spk::Collision::Constants::EpaMaxIterations && !faces.empty(); ++iteration)
			{
				const auto compare = [](const Face &left, const Face &right) {
					return left.distance < right.distance;
				};
				const Face nearest = *std::min_element(faces.begin(), faces.end(), compare);
				const Vertex next = support(nearest.normal);
				const double gap = next.point.dot(nearest.normal) - nearest.distance;
				if (!std::isfinite(gap) || gap < -Tolerance)
				{
					return result;
				}
				if (gap <= Tolerance)
				{
					// Coplanar triangulated faces may share a plane. Select
					// a triangle whose closest point actually lies at its foot.
					for (const auto &candidate : faces)
					{
						if (std::abs(candidate.distance - nearest.distance) > Tolerance)
						{
							continue;
						}
						std::array<Point, 4> points{};
						for (std::size_t i = 0; i < 3; ++i)
						{
							points[i] = vertices[candidate.indices[i]].point;
						}
						std::size_t count = 3;
						std::array<double, 4> weights{};
						const Point closest = ConvexContact::reduce(points, count, &weights);
						if ((closest - times(nearest.normal, nearest.distance)).length() > Tolerance)
						{
							continue;
						}
						Witness witness{};
						for (std::size_t i = 0; i < 3; ++i)
						{
							const auto &source = vertices[candidate.indices[i]].witness;
							witness.moving += times(source.moving, weights[i]);
							witness.obstacle += times(source.obstacle, weights[i]);
						}
						result.status = nearest.distance > Tolerance ? Status::InitialOverlap : Status::InitialContact;
						result.normal = -nearest.normal;
						result.penetrationDepth = nearest.distance;
						result.witness = witness;
						return result;
					}
					return result;
				}
				horizon.clear();
				const auto edge = [&](std::size_t from, std::size_t to) {
					const auto reverse = std::find(horizon.begin(), horizon.end(), std::pair{to, from});
					if (reverse == horizon.end())
					{
						horizon.emplace_back(from, to);
					}
					else
					{
						horizon.erase(reverse);
					}
				};
				const auto visible = [&](const Face &candidate) {
					if (candidate.normal.dot(next.point - vertices[candidate.indices[0]].point) <= 0)
					{
						return false;
					}
					for (std::size_t i = 0; i < 3; ++i)
					{
						edge(candidate.indices[i], candidate.indices[(i + 1) % 3]);
					}
					return true;
				};
				faces.erase(std::remove_if(faces.begin(), faces.end(), visible), faces.end());
				if (horizon.empty())
				{
					return result;
				}
				const auto index = vertices.size();
				vertices.push_back(next);
				for (const auto &[from, to] : horizon)
				{
					const auto expanded = face(vertices, from, to, index);
					if (!expanded)
					{
						return result;
					}
					faces.push_back(*expanded);
				}
			}
			return result;
		}
	}
}
