#include "collision/collider.hpp"

#include <algorithm>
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
		bool matches(const Geometry::BVH::Filter &filter, const Collider &collider)
		{
			return (!filter.layers || (*filter.layers & collider.layerMask()).any()) &&
				   (!filter.tags || (*filter.tags & collider.tagMask()).any());
		}
	}

	struct Collider::Dispatch
	{
		std::deque<PendingEvent> pending;
		bool running = false;
	};

	Collider::Dispatch &Collider::_dispatch()
	{
		static thread_local Dispatch state;
		return state;
	}

	void Collider::_queueContactEvent(ContactEvent event, const Contact &contact)
	{
		_dispatch().pending.push_back({this, _contactLifetime, event, contact});
	}

	void Collider::_flushContactEvents()
	{
		auto &state = _dispatch();
		if (state.running)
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
				case ContactEvent::AABBEnter:
					recipient._aabbEnter.triggerAll(next.contact.hit);
					break;
				case ContactEvent::AABBExit:
					recipient._aabbExit.triggerAll(next.contact.hit);
					break;
				case ContactEvent::CollisionEnter:
					recipient._collisionEnter.triggerAll(next.contact.hit);
					break;
				case ContactEvent::CollisionExit:
					recipient._collisionExit.triggerAll(next.contact.hit);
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

	void Collider::_replaceContacts(Contacts next)
	{
		const auto transition = [&](ContactEvent event, const Contact &contact) {
			auto *other = const_cast<Collider *>(contact.hit.other.collider);
			_queueContactEvent(event, contact);
			if (other != nullptr && !contact.otherLifetime.expired())
			{
				Contact reverse{{contact.hit.other, contact.hit.self}, _contactLifetime, contact.exact};
				other->_queueContactEvent(event, reverse);
			}
		};

		for (const auto &[key, old] : _contacts)
		{
			const auto found = next.find(key);
			if (old.exact && (found == next.end() || !found->second.exact))
			{
				transition(ContactEvent::CollisionExit, old);
			}
			if (found == next.end())
			{
				transition(ContactEvent::AABBExit, old);
				if (!old.otherLifetime.expired())
				{
					auto &other = *const_cast<Collider *>(old.hit.other.collider);
					other._contacts.erase(_contactKey({old.hit.other, old.hit.self}));
				}
			}
		}
		for (const auto &[key, contact] : next)
		{
			const auto old = _contacts.find(key);
			auto &other = *const_cast<Collider *>(contact.hit.other.collider);
			Contact reverse{{contact.hit.other, contact.hit.self}, _contactLifetime, contact.exact};
			other._contacts.insert_or_assign(_contactKey(reverse.hit), std::move(reverse));
			if (old == _contacts.end())
			{
				transition(ContactEvent::AABBEnter, contact);
			}
			if (contact.exact && (old == _contacts.end() || !old->second.exact))
			{
				transition(ContactEvent::CollisionEnter, contact);
			}
		}
		_contacts = std::move(next);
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

		Contacts next;
		std::vector<ContactShape> ownShapes;
		std::vector<ContactShape> otherShapes;
		bool collected = false;
		engine->_colliderQueryService->query(boundingBox(), _contactFilter, [&](const Collider &other) {
			if (&other == this || !matches(other._contactFilter, *this))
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
					const bool exact = a.shape && b.shape && MeshContact::intersects(*a.shape, a.transform, a.bounds, *b.shape, b.transform, b.bounds);
					Contact contact{{a.participant, b.participant}, other._contactLifetime, exact};
					next.emplace(_contactKey(contact.hit), std::move(contact));
				}
			}
			return true;
		});
		_replaceContacts(std::move(next));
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
		if (_contactFilter.layers == filter.layers && _contactFilter.tags == filter.tags)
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
			return entry.second.exact;
		}));
	}

	Collider::ContactContract Collider::subscribeToAABBEnter(ContactCallback callback)
	{
		return _aabbEnter.subscribe(std::move(callback));
	}

	Collider::ContactContract Collider::ElementContacts::subscribeToAABBEnter(ContactCallback callback)
	{
		return _collider.subscribeToAABBEnter([id = _elementId, callback = std::move(callback)](const AABBHit &hit) {
			if (hit.self.elementId == id)
			{
				callback(hit);
			}
		});
	}

	Collider::ContactContract Collider::subscribeToAABBExit(ContactCallback callback)
	{
		return _aabbExit.subscribe(std::move(callback));
	}

	Collider::ContactContract Collider::ElementContacts::subscribeToAABBExit(ContactCallback callback)
	{
		return _collider.subscribeToAABBExit([id = _elementId, callback = std::move(callback)](const AABBHit &hit) {
			if (hit.self.elementId == id)
			{
				callback(hit);
			}
		});
	}

	Collider::ContactContract Collider::subscribeToCollisionEnter(ContactCallback callback)
	{
		return _collisionEnter.subscribe(std::move(callback));
	}

	Collider::ContactContract Collider::ElementContacts::subscribeToCollisionEnter(ContactCallback callback)
	{
		return _collider.subscribeToCollisionEnter([id = _elementId, callback = std::move(callback)](const AABBHit &hit) {
			if (hit.self.elementId == id)
			{
				callback(hit);
			}
		});
	}

	Collider::ContactContract Collider::subscribeToCollisionExit(ContactCallback callback)
	{
		return _collisionExit.subscribe(std::move(callback));
	}

	Collider::ContactContract Collider::ElementContacts::subscribeToCollisionExit(ContactCallback callback)
	{
		return _collider.subscribeToCollisionExit([id = _elementId, callback = std::move(callback)](const AABBHit &hit) {
			if (hit.self.elementId == id)
			{
				callback(hit);
			}
		});
	}

}
