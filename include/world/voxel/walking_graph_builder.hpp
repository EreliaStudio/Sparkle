#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "collision/collision_system.hpp"
#include "motion/character_motor.hpp"
#include "navigation/walking_graph.hpp"
#include "world/voxel/chunk_geometry_system.hpp"

namespace spk::World::Voxel
{
	// Reference voxel navigation builder. Sampling is at cell-column
	// centers; multiple floor elevations per column are retained.
	// All links are independently validated using the character motor.
	template <std::int32_t SX, std::int32_t SY, std::int32_t SZ>
	class WalkingGraphBuilder
	{
	public:
		using ChunkType = Chunk<SX, SY, SZ>;
		using GeometrySystem = typename ChunkType::GeometrySystem;
		using Coordinate = World::ChunkCoordinate;
		using Graph = Navigation::WalkingGraph;
		using Vector = spk::Geometry::Vector;

		struct AgentProfile
		{
			double radius = 0.3;
			double height = 1.8;
			CharacterMotor::Config motor;
		};

		struct Product
		{
			Graph graph;
			AgentProfile profile;
			std::uint64_t sourceIdentity = 0;
			std::uint64_t sourceEpoch = 0;
			std::uint64_t world = 0;
			std::uint64_t sceneStamp = 0;
			std::map<Coordinate, std::uint64_t> revisionCollection;

			[[nodiscard]] bool isCurrent(const GeometrySystem &source) const
			{
				if (source.identity() != sourceIdentity || source.epoch() != sourceEpoch)
				{
					return false;
				}
				for (const auto &[coordinate, revision] : revisionCollection)
				{
					const auto *publication = source.tryGet(coordinate);
					if (publication == nullptr || publication->revision != revision)
					{
						return false;
					}
				}
				return true;
			}
		};

		[[nodiscard]] static spk::Geometry::Capsule capsuleAt(const Vector &foot, const AgentProfile &profile)
		{
			return {{foot + Vector{0.0, profile.radius, 0.0}, foot + Vector{0.0, profile.height - profile.radius, 0.0}}, profile.radius};
		}

		// Owner-thread call with the collision view captured after source
		// synchronization. A global source epoch invalidates this reference
		// product on any terrain edit, including edits in a clearance halo.
		[[nodiscard]] static Product build(
			const GeometrySystem &source,
			CollisionSystem &collision,
			std::vector<Coordinate> coordinates,
			const AgentProfile &profile,
			CollisionSystem::Filter filter = {})
		{
			if (!std::isfinite(profile.radius) || profile.radius <= 0.0 || !std::isfinite(profile.height) || profile.height < 2.0 * profile.radius || !std::isfinite(profile.motor.skin) || profile.motor.skin <= 0.0 || profile.motor.skin >= profile.radius || !std::isfinite(profile.motor.minimumGroundNormalY) || profile.motor.minimumGroundNormalY <= 0.0 || profile.motor.minimumGroundNormalY > 1.0)
			{
				throw Exception("Walking graph requires a valid upright capsule profile");
			}
			if (source.engine() == nullptr || source.engine() != collision.engine())
			{
				throw Exception("Walking graph and collision system must share an engine");
			}
			const auto scene = collision.capture();
			filter.triggers = false;
			filter.queryOnly = false;
			Product result;
			result.profile = profile;
			result.sourceIdentity = source.identity();
			result.sourceEpoch = source.epoch();
			result.world = scene.world();
			result.sceneStamp = scene.stamp();

			using Column = std::pair<std::int64_t, std::int64_t>;
			struct Sample
			{
				Vector position;
				std::uint64_t revision;
			};
			std::map<Column, std::vector<Sample>> samples;
			bool complete = scene.hasCoverageSources() && source.collection() != nullptr;
			std::sort(coordinates.begin(), coordinates.end());
			coordinates.erase(std::unique(coordinates.begin(), coordinates.end()), coordinates.end());
			for (const auto &coordinate : coordinates)
			{
				const auto *publication = source.tryGet(coordinate);
				if (publication == nullptr)
				{
					complete = false;
					continue;
				}
				result.revisionCollection.emplace(coordinate, publication->revision);
				const auto origin = ChunkType::chunkCoordinateToWorld(coordinate);
				const auto vertices = publication->physical.vertices();
				const auto indices = publication->physical.indices();
				for (std::size_t index = 0; index + 2 < indices.size(); index += 3)
				{
					const spk::Geometry::Triangle triangle{vertices[indices[index]], vertices[indices[index + 1]], vertices[indices[index + 2]]};
					const auto cross = (triangle.b - triangle.a).cross(triangle.c - triangle.a);
					const double length = std::hypot(cross.x, cross.y, cross.z);
					if (length == 0.0 || !std::isfinite(length))
					{
						continue;
					}
					const double normalY = cross.y / length;
					if (normalY < profile.motor.minimumGroundNormalY)
					{
						continue;
					}
					const int x0 = std::max(0, static_cast<int>(std::floor(std::min({triangle.a.x, triangle.b.x, triangle.c.x}))));
					const int x1 = std::min(SX - 1, static_cast<int>(std::floor(std::max({triangle.a.x, triangle.b.x, triangle.c.x}))));
					const int z0 = std::max(0, static_cast<int>(std::floor(std::min({triangle.a.z, triangle.b.z, triangle.c.z}))));
					const int z1 = std::min(SZ - 1, static_cast<int>(std::floor(std::max({triangle.a.z, triangle.b.z, triangle.c.z}))));
					for (int z = z0; z <= z1; ++z)
					{
						for (int x = x0; x <= x1; ++x)
						{
							const spk::Geometry::Ray ray({x + 0.5, static_cast<double>(SY) + 1.0, z + 0.5}, {0, -1, 0}, static_cast<double>(SY) + 2.0);
							const auto hit = spk::Geometry::RayIntersectionAlgorithm::intersect(ray, triangle);
							if (hit.status != spk::Geometry::RayIntersection::Status::Hit)
							{
								if (hit.status == spk::Geometry::RayIntersection::Status::Indeterminate)
								{
									complete = false;
								}
								continue;
							}
							// A sphere tangent to a slope needs its center
							// offset by radius / normalY, not simply radius.
							const Vector foot{static_cast<double>(origin.x) + x + 0.5, static_cast<double>(origin.y) + hit.point.y + profile.radius / normalY - profile.radius + profile.motor.skin, static_cast<double>(origin.z) + z + 0.5};
							const auto clearance = CharacterMotor::validatePose(scene, capsuleAt(foot, profile), filter);
							if (clearance == CharacterMotor::Status::Complete)
							{
								samples[{origin.x + x, origin.z + z}].push_back({foot, publication->revision});
							}
							else if (clearance != CharacterMotor::Status::InitialOverlap)
							{
								complete = false;
							}
						}
					}
				}
			}

			Graph::Builder builder;
			std::map<Column, std::vector<Graph::NodeId>> columns;
			std::vector<Vector> positions;
			for (auto &[column, values] : samples)
			{
				std::sort(values.begin(), values.end(), [](const Sample &a, const Sample &b) {
					return a.position.y < b.position.y;
				});
				std::optional<double> previous;
				for (const auto &sample : values)
				{
					if (previous && std::abs(*previous - sample.position.y) <= 1e-8)
					{
						continue;
					}
					previous = sample.position.y;
					const auto id = builder.addNode({sample.position, sample.revision});
					positions.push_back(sample.position);
					columns[column].push_back(id);
				}
			}
			const std::array<Column, 4> offsets{Column{-1, 0}, Column{0, -1}, Column{0, 1}, Column{1, 0}};
			auto motor = profile.motor;
			motor.gravity = 0.0;
			motor.maximumRecovery = 0.0;
			for (const auto &[column, ids] : columns)
			{
				for (const auto &offset : offsets)
				{
					const auto neighbor = columns.find({column.first + offset.first, column.second + offset.second});
					if (neighbor == columns.end())
					{
						continue;
					}
					for (const auto from : ids)
					{
						for (const auto to : neighbor->second)
						{
							const auto delta = positions[to] - positions[from];
							// Walking only. Jump, fall and other action links
							// require their own explicit traversal contracts.
							const double slopeRise = std::sqrt(std::max(0.0, 1.0 - motor.minimumGroundNormalY * motor.minimumGroundNormalY)) / motor.minimumGroundNormalY;
							if (delta.y > std::max(motor.stepHeight, slopeRise) + 1e-6 || delta.y < -std::max(motor.groundSnap, slopeRise) - 1e-6)
							{
								continue;
							}
							const auto motion = CharacterMotor::step(scene, capsuleAt(positions[from], profile), motor, {{delta.x, 0, delta.z}, false}, {0.0, true}, 1.0, filter);
							if (motion.status != CharacterMotor::Status::Complete)
							{
								if (motion.status != CharacterMotor::Status::InitialOverlap)
								{
									complete = false;
								}
								continue;
							}
							const auto error = motion.displacement - delta;
							if (motion.state.grounded && std::hypot(error.x, error.y, error.z) <= 2.0 * motor.skin + 1e-6)
							{
								builder.addEdge(from, to, std::hypot(delta.x, delta.y, delta.z));
							}
						}
					}
				}
			}
			builder.setCoverageComplete(complete && result.isCurrent(source));
			result.graph = builder.build();
			return result;
		}
	};
}
