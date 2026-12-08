#include "collision/collider.hpp"

#include "collision/constants.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <deque>
#include <exception>
#include <utility>

#include "engine/engine_headless.hpp"
#include "exception.hpp"
#include "mesh_contact.hpp"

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
		bool volumeOverlaps(const Shape &zone, const Shape &target)
		{
			if (!zone.shape || !target.shape || zone.shape->empty() || target.shape->empty() || !zone.bounds.overlaps(target.bounds))
			{
				return false;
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

	}
	bool Collider::_acceptsContact(const Collider &other) const
	{
		return (!_contactFilter.layers || (*_contactFilter.layers & other.layerMask()).any()) &&
			   (!_contactFilter.tags || (*_contactFilter.tags & other.tagMask()).any()) &&
			   (!_contactFilter.groups || (*_contactFilter.groups & other.groupMask()).any());
	}

	struct Collider::Dispatch
	{
		std::deque<PendingEvent> pending;
		bool running = false;
		std::size_t batchDepth = 0;
	};

	Collider::Dispatch &Collider::_dispatch()
	{
		static thread_local Dispatch state;
		return state;
	}

	void Collider::_queueContactEvent(ContactEvent event, const Contact &contact)
	{
		auto &state = _dispatch();
		// If there is no earlier event to dispatch, nobody can subscribe in
		// response to an earlier callback before this event would be delivered.
		// Preserve the full queue during reentrancy or when an event is pending.
		if (!state.running && state.pending.empty() && event != ContactEvent::Entry && event != ContactEvent::Exit)
		{
			const auto *channel = event == ContactEvent::AABBEnter || event == ContactEvent::AABBExit ? &_aabbChannel : (event == ContactEvent::ContactEnter || event == ContactEvent::ContactExit ? &_contactChannel : &_penetrationChannel);
			const bool entering = event == ContactEvent::AABBEnter || event == ContactEvent::ContactEnter || event == ContactEvent::PenetrationEnter;
			if ((entering ? channel->_entry : channel->_exit).empty())
			{
				return;
			}
		}
		state.pending.push_back({this, _contactLifetime, event, contact});
	}

	void Collider::_beginContactBatch()
	{
		++_dispatch().batchDepth;
	}

	void Collider::_endContactBatch()
	{
		--_dispatch().batchDepth;
		_flushContactEvents();
	}

	void Collider::_flushContactEvents()
	{
		auto &state = _dispatch();
		if (state.running || state.batchDepth != 0)
		{
			return;
		}
		state.running = true;
		std::exception_ptr failure;
		while (!state.pending.empty())
		{
			auto next = std::move(state.pending.front());
			state.pending.pop_front();
			if (next.recipientLifetime.expired())
			{
				continue;
			}
			if (next.contact.otherLifetime.expired())
			{
				next.contact.hit.other.collider = nullptr;
			}
			auto &recipient = *next.recipient;
			try
			{
				switch (next.event)
				{
				case ContactEvent::Entry:
					recipient._entry.triggerAll(next.contact.hit);
					break;
				case ContactEvent::Exit:
					recipient._exit.triggerAll(next.contact.hit);
					break;
				case ContactEvent::AABBEnter:
					recipient._aabbChannel.publish(Collision::Status::Entry, {next.contact.hit.self, next.contact.hit.other});
					break;
				case ContactEvent::AABBExit:
					recipient._aabbChannel.publish(Collision::Status::Exit, {next.contact.hit.self, next.contact.hit.other});
					break;
				case ContactEvent::ContactEnter:
					recipient._contactChannel.publish(Collision::Status::Entry, next.contact.hit);
					break;
				case ContactEvent::ContactExit:
					recipient._contactChannel.publish(Collision::Status::Exit, next.contact.hit);
					break;
				case ContactEvent::PenetrationEnter:
					recipient._penetrationChannel.publish(Collision::Status::Entry, next.contact.hit);
					break;
				case ContactEvent::PenetrationExit:
					recipient._penetrationChannel.publish(Collision::Status::Exit, next.contact.hit);
					break;
				}
			} catch (...)
			{
				if (!failure)
				{
					failure = std::current_exception();
				}
			}
		}
		state.running = false;
		if (failure)
		{
			std::rethrow_exception(failure);
		}
	}

	Collider::ContactKey Collider::_contactKey(const AABBHit &hit)
	{
		return {hit.other.colliderId, hit.self.elementId, hit.self.geometryIndex, hit.other.elementId, hit.other.geometryIndex};
	}

	void Collider::_replaceContacts(ContactCandidates &&next)
	{
		const auto reversed = [&](const Contact &contact) {
			auto hit = contact.hit;
			std::swap(hit.self, hit.other);
			if (hit.normal)
			{
				*hit.normal = -*hit.normal;
			}
			auto hint = contact.meshHint;
			if (hint)
			{
				std::swap(hint->first, hint->second);
			}
			return Contact{std::move(hit), _contactLifetime, contact.classification, hint, contact.surfaceSeparationChecked};
		};
		const auto transition = [&](ContactEvent event, const Contact &contact) {
			auto *other = const_cast<Collider *>(contact.hit.other.collider);
			_queueContactEvent(event, contact);
			if (other != nullptr && !contact.otherLifetime.expired())
			{
				other->_queueContactEvent(event, reversed(contact));
			}
		};

		// Keep the same sorted transition order as the previous map, but
		// reuse existing contact nodes when the pair survives an edition.
		const auto less = [](const auto &a, const auto &b) {
			return a.first < b.first;
		};
		if (!std::is_sorted(next.begin(), next.end(), less))
		{
			std::stable_sort(next.begin(), next.end(), less);
		}
		const auto equal = [](const auto &a, const auto &b) {
			return a.first == b.first;
		};
		next.erase(std::unique(next.begin(), next.end(), equal), next.end());
		auto found = next.begin();
		for (auto it = _contacts.begin(); it != _contacts.end();)
		{
			const auto &[key, old] = *it;
			while (found != next.end() && found->first < key)
			{
				++found;
			}
			const bool retained = found != next.end() && found->first == key;
			const auto classification = retained ? found->second.classification : Classification::None;
			if (old.classification != Classification::None && classification == Classification::None)
			{
				transition(ContactEvent::Exit, old);
			}
			if (old.classification != classification)
			{
				if (old.classification == Classification::Contact)
				{
					transition(ContactEvent::ContactExit, old);
				}
				else if (old.classification == Classification::Penetration)
				{
					transition(ContactEvent::PenetrationExit, old);
				}
			}
			if (!retained)
			{
				transition(ContactEvent::AABBExit, old);
				if (!old.otherLifetime.expired())
				{
					auto &other = *const_cast<Collider *>(old.hit.other.collider);
					other._contacts.erase(_contactKey({old.hit.other, old.hit.self}));
				}
				it = _contacts.erase(it);
			}
			else
			{
				++it;
			}
		}
		for (auto &[key, contact] : next)
		{
			const auto old = _contacts.find(key);
			auto &other = *const_cast<Collider *>(contact.hit.other.collider);
			auto reverse = reversed(contact);
			other._contacts.insert_or_assign(_contactKey(reverse.hit), std::move(reverse));
			if (old == _contacts.end())
			{
				transition(ContactEvent::AABBEnter, contact);
			}
			if (contact.classification != Classification::None && (old == _contacts.end() || old->second.classification == Classification::None))
			{
				transition(ContactEvent::Entry, contact);
			}
			if (old == _contacts.end() || old->second.classification != contact.classification)
			{
				if (contact.classification == Classification::Contact)
				{
					transition(ContactEvent::ContactEnter, contact);
				}
				else if (contact.classification == Classification::Penetration)
				{
					transition(ContactEvent::PenetrationEnter, contact);
				}
			}
			_contacts.insert_or_assign(key, std::move(contact));
		}
		_flushContactEvents();
	}

	void Collider::_clearContacts()
	{
		_replaceContacts({});
	}

	CollisionParticipant Collider::_participant(std::uint64_t elementId, std::string elementName, std::size_t geometryIndex) const
	{
		return {this, _contactId, elementId, std::move(elementName), geometryIndex};
	}

	void Collider::_collectContactShapes(std::vector<ContactShape> &shapes) const
	{
		shapes.push_back({_participant(), boundingBox(), std::nullopt});
	}

	void Collider::_refreshContacts()
	{
		auto *engine = context();
		if (engine == nullptr || !engine->_collisionBVH.contains(*this) || !isEffectivelyActive() || !hasGeometry())
		{
			_clearContacts();
			return;
		}

		// Scratch is local to the thread and borrowed only during the query.
		// A custom collider that reenters collection receives private storage.
		struct Scratch
		{
			std::vector<ContactShape> ownShapes;
			std::vector<ContactShape> otherShapes;
			ContactCandidates next;
			bool busy = false;
		};
		static thread_local Scratch shared;
		Scratch local;
		auto &scratch = shared.busy ? local : shared;
		struct Lease
		{
			Scratch &scratch;
			explicit Lease(Scratch &value) :
				scratch(value)
			{
				scratch.busy = true;
			}
			~Lease()
			{
				scratch.ownShapes.clear();
				scratch.otherShapes.clear();
				scratch.next.clear();
				scratch.busy = false;
			}
		};
		{
			const Lease lease(scratch);
			auto &next = scratch.next;
			next.reserve(_contacts.size());
			auto &ownShapes = scratch.ownShapes;
			auto &otherShapes = scratch.otherShapes;
			bool collected = false;
			engine->_colliderQueryService.query(boundingBox(), _contactFilter, [&](const Collider &other) {
				if (&other == this || !other._acceptsContact(*this))
				{
					return true;
				}
				if (!collected)
				{
					_collectContactShapes(ownShapes);
					collected = true;
				}
				otherShapes.clear();
				other._collectContactShapes(otherShapes);
				for (const auto &a : ownShapes)
				{
					for (const auto &b : otherShapes)
					{
						if (!a.bounds.overlaps(b.bounds))
						{
							continue;
						}
						Contact contact{{a.participant, b.participant}, other._contactLifetime};
						const auto key = _contactKey(contact.hit);
						const bool meshPair = a.shape && b.shape;
						if (meshPair)
						{
							const auto old = _contacts.find(key);
							if (old != _contacts.end())
							{
								contact.meshHint = old->second.meshHint;
							}
						}
						if (meshPair && MeshContact::intersects(*a.shape, a.transform, a.bounds, *b.shape, b.transform, b.bounds, &contact.meshHint))
						{
							// Surface intersection has no general volumetric penetration depth.
							contact.classification = Classification::Contact;
							contact.hit.surfaceOnly = true;
							// A contact with no possible axis-aligned escape depth
							// cannot need a penetration correction. Re-evaluate on
							// every contact refresh, even without an Entry event.
							contact.surfaceSeparationChecked = !MeshContact::hasSeparationDepth(a.bounds, b.bounds);
						}
						if (meshPair && contact.classification == Classification::None &&
							((_isTrigger && volumeOverlaps(a, b)) || (other._isTrigger && volumeOverlaps(b, a))))
						{
							contact.classification = Classification::Contact;
							contact.surfaceSeparationChecked = true;
						}
						next.emplace_back(key, std::move(contact));
					}
				}
				return true;
			});
			_replaceContacts(std::move(next));
		}
	}

	void Collider::_watchActivation()
	{
		_ancestorActivation.clear();
		_ancestorDeactivation.clear();
		_ancestorParent.clear();
		for (Entity *current = owner(); current != nullptr; current = current->parent())
		{
			_ancestorActivation.push_back(current->subscribeToActivation([this]() {
				_refreshContacts();
			}));
			_ancestorDeactivation.push_back(current->subscribeToDeactivation([this]() {
				_refreshContacts();
			}));
			_ancestorParent.push_back(current->subscribeToParentEdition([this](const Entity *) {
				_watchActivation();
				_refreshContacts();
			}));
		}
	}

	void Collider::setContactFilter(Geometry::BVH::Filter filter)
	{
		if (_contactFilter.layers == filter.layers && _contactFilter.tags == filter.tags && _contactFilter.groups == filter.groups)
		{
			return;
		}
		_contactFilter = std::move(filter);
		_refreshContacts();
	}

	std::size_t Collider::aabbContactCount() const noexcept
	{
		return _contacts.size();
	}

	std::size_t Collider::collisionContactCount() const noexcept
	{
		return static_cast<std::size_t>(std::ranges::count_if(_contacts, [](const auto &entry) {
			return entry.second.classification != Classification::None;
		}));
	}

	std::size_t Collider::contactCount() const noexcept
	{
		return static_cast<std::size_t>(std::ranges::count_if(_contacts, [](const auto &entry) {
			return entry.second.classification == Classification::Contact;
		}));
	}

	std::size_t Collider::penetrationCount() const noexcept
	{
		return static_cast<std::size_t>(std::ranges::count_if(_contacts, [](const auto &entry) {
			return entry.second.classification == Classification::Penetration;
		}));
	}

	std::size_t Collider::unclassifiedCollisionCount() const noexcept
	{
		return static_cast<std::size_t>(std::ranges::count_if(_contacts, [](const auto &entry) {
			return entry.second.classification == Classification::Unclassified;
		}));
	}
}
