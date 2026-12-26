#include "engine/shadow_data/result_collection.hpp"

#include <atomic>
#include <map>
#include <stdexcept>
#include <utility>

namespace spk::ShadowMap
{
	struct ResultCollection::Entry final
	{
		ThreadSafeSlot<Result> slot;
		std::atomic_bool closed = false;
		WindowSurface::DestructionContract destruction;
	};

	struct ResultCollection::State final
	{
		std::mutex mutex;
		std::map<UUID, std::shared_ptr<Entry>> entries;
	};

	ResultCollection::ResultCollection() :
		_state(std::make_shared<State>())
	{
	}

	ResultCollection::Slot::Slot(std::shared_ptr<Entry> entry) noexcept :
		_entry(std::move(entry))
	{
	}

	bool ResultCollection::Slot::closed() const noexcept
	{
		return _entry == nullptr || _entry->closed.load(std::memory_order_acquire);
	}

	std::shared_ptr<const Result> ResultCollection::Slot::latest() const noexcept
	{
		return _entry == nullptr ? nullptr : _entry->slot.acquireLatest();
	}

	std::optional<Result> ResultCollection::Slot::merge(Result::Entry result) const
	{
		if (_entry == nullptr)
		{
			return std::nullopt;
		}
		const auto old = _entry->slot.acquireLatest();
		Result merged = old != nullptr ? *old : Result{};
		auto previous = merged.entries.find(result.registrationOrder);
		if (previous != merged.entries.end() &&
			previous->second.admission == result.admission &&
			(previous->second.generation >= result.generation ||
			 previous->second.captureOrdinal > result.captureOrdinal))
		{
			return std::nullopt;
		}
		merged.entries.insert_or_assign(result.registrationOrder, std::move(result));
		return merged;
	}

	bool ResultCollection::Slot::publish(
		Result merged,
		const AdmissionPredicate &admissionCurrent)
	{
		if (_entry == nullptr)
		{
			return false;
		}
		std::erase_if(merged.entries, [&](const auto &item) {
			return !admissionCurrent(item.second.registrationOrder, item.second.admission);
		});
		_entry->slot.publish(std::move(merged));
		return true;
	}

	std::shared_ptr<ResultCollection::Entry> ResultCollection::_find(const WindowSurface &surface) const
	{
		std::lock_guard lock(_state->mutex);
		const auto it = _state->entries.find(surface.identity());
		return it == _state->entries.end() ? nullptr : it->second;
	}

	std::shared_ptr<ResultCollection::Entry> ResultCollection::_getOrCreate(WindowSurface &surface)
	{
		if (surface.lifeCycle() != WindowLifeCycle::Ready)
		{
			return nullptr;
		}
		if (auto existing = _find(surface); existing != nullptr)
		{
			return !existing->closed.load(std::memory_order_acquire) &&
						   surface.lifeCycle() == WindowLifeCycle::Ready
					   ? existing
					   : nullptr;
		}

		auto candidate = std::make_shared<Entry>();
		const std::weak_ptr<State> weakState = _state;
		const std::weak_ptr<Entry> weakEntry = candidate;
		const UUID identity = surface.identity();

		try
		{
			// Surface serializes subscription with its transition to Releasing.
			// This callback owns neither the Channel nor the Entry.
			candidate->destruction = surface.subscribeToDestruction([weakState, weakEntry, identity] {
				auto entry = weakEntry.lock();
				if (entry == nullptr)
				{
					return;
				}
				auto state = weakState.lock();
				if (state == nullptr)
				{
					entry->closed.store(true, std::memory_order_release);
					return;
				}

				std::shared_ptr<Entry> retired;
				{
					std::lock_guard lock(state->mutex);
					entry->closed.store(true, std::memory_order_release);
					const auto it = state->entries.find(identity);
					if (it != state->entries.end() && it->second == entry)
					{
						retired = std::move(it->second);
						state->entries.erase(it);
					}
				}
				// A possibly reentrant RAII resignation occurs only after unlock.
			});
		} catch (const std::logic_error &)
		{
			// Another thread began releasing the Surface before subscription.
			return nullptr;
		}

		std::shared_ptr<Entry> result;
		{
			std::lock_guard lock(_state->mutex);
			if (!candidate->closed.load(std::memory_order_acquire) &&
				surface.lifeCycle() == WindowLifeCycle::Ready)
			{
				auto [it, inserted] = _state->entries.try_emplace(identity, candidate);
				result = it->second;
			}
		}
		// A discarded candidate resigns its contract outside the dictionary lock.
		if (result != nullptr && result->closed.load(std::memory_order_acquire))
		{
			return nullptr;
		}
		return result;
	}

	ResultCollection::Slot ResultCollection::prepare(WindowSurface &surface)
	{
		return Slot(_getOrCreate(surface));
	}

	std::shared_ptr<const Result> ResultCollection::acquireLatest(const WindowSurface &surface) const
	{
		if (surface.lifeCycle() != WindowLifeCycle::Ready)
		{
			return nullptr;
		}
		const auto entry = _find(surface);
		if (entry == nullptr || entry->closed.load(std::memory_order_acquire))
		{
			return nullptr;
		}
		const auto result = entry->slot.acquireLatest();
		if (entry->closed.load(std::memory_order_acquire) || surface.lifeCycle() != WindowLifeCycle::Ready)
		{
			return nullptr;
		}
		return result;
	}

	std::optional<Result::Entry> ResultCollection::resolveShadowResult(
		const WindowSurface &surface,
		const Light::Selection::Entry &capturedLight,
		std::uint64_t captureOrdinal,
		const AdmissionPredicate &admissionCurrent) const
	{
		if (!capturedLight.castsShadows ||
			(capturedLight.type == Light::Selection::Type::Point &&
			 capturedLight.pointShadowStatus != Light::Selection::Entry::PointShadowStatus::Selected))
		{
			return std::nullopt;
		}
		const auto published = acquireLatest(surface);
		if (published == nullptr)
		{
			return std::nullopt;
		}
		const auto it = published->entries.find(capturedLight.registrationOrder);
		if (it == published->entries.end())
		{
			return std::nullopt;
		}
		const Result::Entry &result = it->second;
		if (result.admission != capturedLight.admission ||
			result.captureOrdinal > captureOrdinal ||
			result.light.type != capturedLight.type ||
			!result.depthTexture.valid())
		{
			return std::nullopt;
		}
		return admissionCurrent(result.registrationOrder, result.admission)
				   ? std::optional<Result::Entry>{result}
				   : std::nullopt;
	}
}
