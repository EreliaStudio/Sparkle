#pragma once

#include <algorithm>
#include <optional>
#include <vector>

#include "collision/collision_system.hpp"

namespace spk
{
	// Explicit, per-body tracker. Sample committed poses only. A partial
	// query cannot certify an exit, so an incomplete sample changes no state.
	class TriggerTracker
	{
	public:
		enum class Transition
		{
			Enter,
			Stay,
			Exit
		};

		struct Event
		{
			CollisionSystem::Key trigger;
			Transition transition;
		};

		struct Result
		{
			CollisionSystem::Status status = CollisionSystem::Status::Indeterminate;
			std::vector<Event> eventContainer;
		};

	private:
		std::optional<CollisionSystem::Key> _source;
		std::vector<CollisionSystem::Key> _activeContainer;
		std::optional<std::uint64_t> _lastStamp;

	public:
		void reset()
		{
			_source.reset();
			_activeContainer.clear();
			_lastStamp.reset();
		}

		[[nodiscard]] Result sample(const CollisionSystem::View &view, CollisionSystem::Key source)
		{
			if ((_source && *_source != source) || (_lastStamp && view.stamp() <= *_lastStamp))
			{
				return {};
			}
			const auto region = view.region(source);
			if (!region)
			{
				return {};
			}
			CollisionSystem::Filter filter;
			filter.solids = false;
			filter.queryOnly = false;
			filter.sourceCollider = source;
			const auto hits = view.overlap(*region, filter);
			if (hits.status != CollisionSystem::Status::Complete || !hits.coverageComplete)
			{
				return {hits.status, {}};
			}
			std::vector<CollisionSystem::Key> next;
			next.reserve(hits.hitContainer.size());
			for (const auto &hit : hits.hitContainer)
			{
				next.push_back(hit.collider);
			}
			std::sort(next.begin(), next.end());
			next.erase(std::unique(next.begin(), next.end()), next.end());

			Result result{CollisionSystem::Status::Complete, {}};
			for (const auto key : next)
			{
				result.eventContainer.push_back({key, std::binary_search(_activeContainer.begin(), _activeContainer.end(), key) ? Transition::Stay : Transition::Enter});
			}
			for (const auto key : _activeContainer)
			{
				if (!std::binary_search(next.begin(), next.end(), key))
				{
					result.eventContainer.push_back({key, Transition::Exit});
				}
			}
			_activeContainer = std::move(next);
			_source = source;
			_lastStamp = view.stamp();
			return result;
		}
	};
}
