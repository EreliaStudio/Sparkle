#include "engine/trigger_system3d.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <numbers>
#include <optional>
#include <set>
#include <vector>

#include "engine/engine_headless.hpp"
#include "geometry/mesh_intersection.hpp"
#include "system/services.hpp"

namespace spk
{
	namespace
	{
		using Point = ShapeCasting::Point;

		Point worldPoint(const Matrix4x4 &matrix, const Vector3 &point)
		{
			return {
				matrix[0][0] * static_cast<double>(point.x) + matrix[1][0] * static_cast<double>(point.y) + matrix[2][0] * static_cast<double>(point.z) + matrix[3][0],
				matrix[0][1] * static_cast<double>(point.x) + matrix[1][1] * static_cast<double>(point.y) + matrix[2][1] * static_cast<double>(point.z) + matrix[3][1],
				matrix[0][2] * static_cast<double>(point.x) + matrix[1][2] * static_cast<double>(point.y) + matrix[2][2] * static_cast<double>(point.z) + matrix[3][2]};
		}

		// Signed solid angle avoids double-counting a ray through a shared edge.
		// A consistently oriented, closed surface winds by +/- 4 pi inside.
		template <typename Shape>
		bool containsPoint(const Shape &zone, const Point &point)
		{
			if (!zone.bounds.contains(Vector3(point)))
			{
				return false;
			}
			const auto vertices = zone.shape->vertices();
			const auto indices = zone.shape->indices();
			double sum = 0;
			for (std::size_t i = 0; i < indices.size(); i += 3)
			{
				const Point a = worldPoint(zone.transform, vertices[indices[i]]) - point;
				const Point b = worldPoint(zone.transform, vertices[indices[i + 1]]) - point;
				const Point c = worldPoint(zone.transform, vertices[indices[i + 2]]) - point;
				const double la = a.length(), lb = b.length(), lc = c.length();
				if (la == 0 || lb == 0 || lc == 0)
				{
					return true;
				}
				sum += 2 * std::atan2(a.dot(b.cross(c)), la * lb * lc + a.dot(b) * lc + b.dot(c) * la + c.dot(a) * lb);
			}
			return std::abs(sum) > 2 * std::numbers::pi_v<double>;
		}

		template <typename Shape>
		bool overlaps(const Shape &zone, const Shape &target)
		{
			if (!zone.shape || !target.shape || zone.shape->empty() || target.shape->empty() || !zone.bounds.overlaps(target.bounds))
			{
				return false;
			}
			if (Geometry::intersects(*zone.shape, zone.transform, *target.shape, target.transform))
			{
				return true;
			}
			// A target is a surface, not an implicit solid. Test referenced
			// vertices, including disconnected pieces wholly inside the zone.
			const auto vertices = target.shape->vertices();
			for (const auto index : target.shape->indices())
			{
				if (containsPoint(zone, worldPoint(target.transform, vertices[index])))
				{
					return true;
				}
			}
			return false;
		}

		template <typename Shape>
		std::optional<Point> translation(const Shape &before, const Shape &after)
		{
			if (!before.shape || !after.shape || before.shape->vertices().data() != after.shape->vertices().data() ||
				before.shape->indices().data() != after.shape->indices().data())
			{
				return std::nullopt;
			}
			for (std::size_t column = 0; column < 3; ++column)
			{
				for (std::size_t row = 0; row < 3; ++row)
				{
					if (before.transform[column][row] != after.transform[column][row])
					{
						return std::nullopt;
					}
				}
			}
			return worldPoint(after.transform, {}) - worldPoint(before.transform, {});
		}

		template <typename Shapes, typename Shape>
		auto matchingPart(const Shapes &shapes, const Shape &part)
		{
			return std::ranges::find_if(shapes, [&](const auto &candidate) {
				return candidate.participant.elementId == part.participant.elementId && candidate.participant.geometryIndex == part.participant.geometryIndex;
			});
		}
	}

	struct TriggerSystem3D::Frame
	{
		struct Body
		{
			TriggerHit hit;
			Collider::GroupMask groups;
			Entity::LayerMask layers;
			Entity::TagMask tags;
			Geometry::AxisAlignedBox bounds;
			std::vector<Collider::ContactShape> shapes;

			[[nodiscard]] bool matches(const Collider::Filter &filter) const
			{
				return (!filter.layers || (*filter.layers & layers).any()) &&
					   (!filter.tags || (*filter.tags & tags).any()) &&
					   (!filter.groups || (*filter.groups & groups).any());
			}

			[[nodiscard]] bool isZone() const
			{
				return (groups & TriggerComponent3D::TriggerMask).any();
			}
		};

		struct Zone
		{
			TriggerComponent3D *component;
			std::weak_ptr<int> lifetime;
			std::uint64_t ownerId;
			Collider::Filter filter;
			bool active;
			std::vector<std::uint64_t> bodies;
			Presence overlaps;
		};

		std::map<std::uint64_t, Body> bodies;
		std::map<std::uint64_t, Zone> zones;
	};

	TriggerSystem3D::TriggerSystem3D() :
		System("Trigger system 3D")
	{
	}

	TriggerSystem3D::~TriggerSystem3D() = default;

	void TriggerSystem3D::attach(EngineHeadless *next)
	{
		if (engine() != next)
		{
			_before.reset();
			_inside.clear();
			System::attach(next);
		}
	}

	std::unique_ptr<TriggerSystem3D::Frame> TriggerSystem3D::_capture()
	{
		auto frame = std::make_unique<Frame>();
		const auto &components = Registry<Component3D, EngineHeadless *>::instance().elements(engine());
		bool active = false;
		for (auto *component : components)
		{
			auto *zone = dynamic_cast<TriggerComponent3D *>(component);
			if (zone == nullptr || zone->owner() == nullptr)
			{
				continue;
			}
			const bool enabled = zone->isEffectivelyActive();
			active = active || enabled;
			frame->zones.emplace(zone->_id, Frame::Zone{zone, zone->_lifetime, zone->owner()->_triggerIdentity, zone->filter(), enabled, {}, {}});
		}
		if (!active)
		{
			return frame;
		}
		for (auto *component : components)
		{
			auto *collider = dynamic_cast<Collider *>(component);
			if (collider == nullptr || collider->owner() == nullptr || !collider->hasGeometry() || !collider->isEffectivelyActive())
			{
				continue;
			}
			auto *owner = collider->owner();
			const auto groups = collider->groupMask();
			const auto layers = collider->layerMask();
			const auto tags = collider->tagMask();
			const bool zoneMesh = (groups & TriggerComponent3D::TriggerMask).any();
			bool needed = false;
			for (auto &[id, zone] : frame->zones)
			{
				if (!zone.active)
				{
					continue;
				}
				if (zoneMesh && zone.ownerId == owner->_triggerIdentity)
				{
					zone.bodies.push_back(collider->_contactId);
					needed = true;
				}
				else if (!zoneMesh && zone.ownerId != owner->_triggerIdentity &&
						 (!zone.filter.layers || (*zone.filter.layers & layers).any()) &&
						 (!zone.filter.tags || (*zone.filter.tags & tags).any()) &&
						 (!zone.filter.groups || (*zone.filter.groups & groups).any()))
				{
					needed = true;
				}
			}
			if (!needed)
			{
				continue;
			}
			if (!owner->_triggerLifetime)
			{
				owner->_triggerLifetime = std::make_shared<int>(0);
			}
			Frame::Body body{TriggerHit(owner->_triggerIdentity, owner, owner->_triggerLifetime), groups, layers, tags, collider->boundingBox(), {}};
			collider->_collectContactShapes(body.shapes);
			frame->bodies.emplace(collider->_contactId, std::move(body));
		}

		// Query the engine's existing BVH; never dispatch events inside a visitor.
		const auto query = services(engine())->colliders;
		for (auto &[id, zone] : frame->zones)
		{
			for (const auto bodyId : zone.bodies)
			{
				const auto &body = frame->bodies.at(bodyId);
				query->query(body.bounds, zone.filter, [&](const Collider &candidate) {
					const auto found = frame->bodies.find(candidate._contactId);
					if (found == frame->bodies.end())
					{
						return true;
					}
					const auto &target = found->second;
					if (target.isZone() || target.hit.entityId() == zone.ownerId || zone.overlaps.contains(target.hit.entityId()))
					{
						return true;
					}
					++_statistics.overlapCandidates;
					for (const auto &part : body.shapes)
					{
						for (const auto &shape : target.shapes)
						{
							if (overlaps(part, shape))
							{
								zone.overlaps.emplace(target.hit.entityId(), target.hit);
								return true;
							}
						}
					}
					return true;
				});
			}
		}
		return frame;
	}

	void TriggerSystem3D::_beginFrame()
	{
		_statistics = {};
		_before = isActive() && engine() != nullptr ? _capture() : nullptr;
		if (!isActive())
		{
			_inside.clear();
		}
	}

	void TriggerSystem3D::_updateState(UpdateContext &)
	{
		if (engine() == nullptr)
		{
			return;
		}
		auto before = std::move(_before);
		auto after = _capture();
		_statistics.zones = after->zones.size();
		enum class Event
		{
			Entry,
			Stay,
			Exit
		};
		struct Pending
		{
			TriggerComponent3D *zone;
			std::weak_ptr<int> lifetime;
			Event event;
			TriggerHit hit;
		};
		std::vector<Pending> pending;
		std::map<std::uint64_t, Presence> next;
		const Presence empty;
		for (const auto &[id, zone] : after->zones)
		{
			const auto priorIt = _inside.find(id);
			const auto &prior = priorIt == _inside.end() ? empty : priorIt->second;
			const Frame::Zone *startZone = nullptr;
			if (before)
			{
				const auto start = before->zones.find(id);
				if (start != before->zones.end())
				{
					startZone = &start->second;
				}
			}
			const auto &start = startZone == nullptr ? prior : startZone->overlaps;
			const auto &end = zone.overlaps;
			const auto emit = [&](Event event, const TriggerHit &hit) {
				pending.push_back({zone.component, zone.lifetime, event, hit});
			};
			const auto transition = [&](const Presence &from, const Presence &to) {
				for (const auto &[entityId, hit] : from)
				{
					if (!to.contains(entityId))
					{
						emit(Event::Exit, hit);
					}
				}
				for (const auto &[entityId, hit] : to)
				{
					if (!from.contains(entityId))
					{
						emit(Event::Entry, hit);
					}
				}
			};
			transition(prior, start);

			// Detect a complete straight-line traversal between the two
			// snapshots, including relative translation of a moving zone.
			// Rotating, rescaled or rebound parts use endpoint detection only.
			Presence crossed;
			if (startZone != nullptr && zone.active && startZone->active)
			{
				for (const auto &[targetId, initial] : before->bodies)
				{
					const auto finalIt = after->bodies.find(targetId);
					const auto entityId = initial.hit.entityId();
					if (initial.isZone() || entityId == zone.ownerId || start.contains(entityId) || end.contains(entityId) ||
						crossed.contains(entityId) || finalIt == after->bodies.end() || !initial.matches(startZone->filter))
					{
						continue;
					}
					const auto &final = finalIt->second;
					if (final.isZone() || final.hit.entityId() != entityId || !final.matches(zone.filter))
					{
						continue;
					}
					bool hit = false;
					for (const auto zoneId : startZone->bodies)
					{
						if (std::ranges::find(zone.bodies, zoneId) == zone.bodies.end())
						{
							continue;
						}
						const auto &oldZone = before->bodies.at(zoneId);
						const auto &newZone = after->bodies.at(zoneId);
						if (!initial.bounds.merged(final.bounds).overlaps(oldZone.bounds.merged(newZone.bounds)))
						{
							continue;
						}
						for (const auto &oldPart : initial.shapes)
						{
							const auto newPart = matchingPart(final.shapes, oldPart);
							if (newPart == final.shapes.end() || !oldPart.shape || oldPart.shape->empty())
							{
								continue;
							}
							const auto moving = translation(oldPart, *newPart);
							for (const auto &oldBoundary : oldZone.shapes)
							{
								const auto newBoundary = matchingPart(newZone.shapes, oldBoundary);
								if (newBoundary == newZone.shapes.end() || !oldBoundary.shape || oldBoundary.shape->empty())
								{
									continue;
								}
								const auto boundary = translation(oldBoundary, *newBoundary);
								if (!moving || !boundary)
								{
									++_statistics.unresolvedSweeps;
									continue;
								}
								const auto relative = *moving - *boundary;
								if (relative == Point{} || !ShapeCasting::sweptBounds(oldPart.bounds, relative).overlaps(oldBoundary.bounds))
								{
									continue;
								}
								++_statistics.sweepCandidates;
								const auto cast = ShapeCasting::cast(*oldPart.shape, oldPart.transform, *oldBoundary.shape, oldBoundary.transform, relative);
								if (cast.hit())
								{
									hit = true;
									break;
								}
								if (cast.status != ShapeCasting::Status::Miss)
								{
									++_statistics.unresolvedSweeps;
								}
							}
							if (hit)
							{
								break;
							}
						}
						if (hit)
						{
							break;
						}
					}
					if (hit)
					{
						crossed.emplace(entityId, final.hit);
					}
				}
			}
			for (const auto &[entityId, hit] : crossed)
			{
				emit(Event::Entry, hit);
				emit(Event::Exit, hit);
			}
			transition(start, end);
			for (const auto &[entityId, hit] : end)
			{
				if (prior.contains(entityId) && start.contains(entityId))
				{
					emit(Event::Stay, hit);
				}
			}
			next.emplace(id, end);
		}
		_inside = std::move(next);

		// Publish only after all queries/state changes. A callback can move a
		// wall, change a filter, or destroy another zone or target safely.
		auto *context = engine();
		std::exception_ptr failure;
		for (const auto &event : pending)
		{
			if (event.lifetime.expired() || event.zone->context() != context)
			{
				continue;
			}
			auto &channel = event.event == Event::Entry ? event.zone->_entry : (event.event == Event::Stay ? event.zone->_stay : event.zone->_exit);
			try
			{
				channel._provider.triggerAll(event.hit);
			} catch (...)
			{
				if (!failure)
				{
					failure = std::current_exception();
				}
			}
		}
		if (failure)
		{
			std::rethrow_exception(failure);
		}
	}
}
