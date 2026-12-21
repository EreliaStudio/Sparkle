#include "engine/light/channel.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <ranges>
#include <utility>

#include "base/exception.hpp"

namespace spk::Light
{
	namespace
	{
		using Entry = Selection::Entry;
		using Status = Entry::PointShadowStatus;

		void selectPointShadows(
			std::vector<Entry> &local,
			const std::vector<std::uint64_t> &history,
			std::size_t target,
			std::size_t maximum,
			float tolerance,
			float hysteresis)
		{
			std::vector<Entry *> candidates;
			for (Entry &entry : local)
			{
				if (entry.type != Selection::Type::Point)
				{
					continue;
				}
				entry.pointShadowStatus = entry.castsShadows ? Status::AtCapacity : Status::Disabled;
				if (entry.castsShadows && entry.score > 0.0f)
				{
					candidates.push_back(&entry);
				}
			}
			std::ranges::sort(candidates, [](const Entry *a, const Entry *b) {
				if (a->score != b->score)
				{
					return a->score > b->score;
				}
				return a->registrationOrder < b->registrationOrder;
			});
			if (target == 0 || candidates.empty())
			{
				return;
			}
			const std::size_t required = std::min(target, candidates.size());
			for (std::size_t i = 0; i < required; ++i)
			{
				candidates[i]->pointShadowStatus = Status::Selected;
			}
			if (required < target || maximum <= required)
			{
				return;
			}

			const float threshold = candidates[target - 1]->score * (1.0f - tolerance);
			std::vector<Entry *> extras;
			for (std::size_t i = target; i < candidates.size(); ++i)
			{
				if (candidates[i]->score >= threshold)
				{
					extras.push_back(candidates[i]);
				}
				else
				{
					candidates[i]->pointShadowStatus = Status::OutsideTolerance;
				}
			}
			std::vector<Entry *> retained;
			const std::size_t slots = maximum - required;
			for (Entry *entry : extras)
			{
				if (std::ranges::find(history, entry->registrationOrder) != history.end() &&
					retained.size() < slots)
				{
					retained.push_back(entry);
					entry->pointShadowStatus = Status::Selected;
				}
			}
			for (Entry *candidate : extras)
			{
				if (candidate->pointShadowStatus == Status::Selected)
				{
					continue;
				}
				if (retained.size() < slots)
				{
					retained.push_back(candidate);
					candidate->pointShadowStatus = Status::Selected;
					continue;
				}
				const auto weakest = std::ranges::min_element(retained, [](const Entry *a, const Entry *b) {
					return a->score < b->score || (a->score == b->score && a->registrationOrder > b->registrationOrder);
				});
				if (weakest != retained.end() &&
					static_cast<double>(candidate->score) >
						static_cast<double>((*weakest)->score) * (1.0 + static_cast<double>(hysteresis)))
				{
					(*weakest)->pointShadowStatus = Status::AtCapacity;
					*weakest = candidate;
					candidate->pointShadowStatus = Status::Selected;
				}
				else
				{
					candidate->pointShadowStatus = Status::Hysteresis;
				}
			}
		}
	}

	void Channel::_invalidateLocked()
	{
		if (_state.generation == std::numeric_limits<std::uint64_t>::max())
		{
			throw spk::Exception("Light::Channel invalidation generation exhausted");
		}
		++_state.generation;
	}

	std::size_t Channel::limit() const
	{
		std::lock_guard lock(_mutex);
		return _settings.limit;
	}

	void Channel::setLimit(std::size_t limit)
	{
		std::lock_guard lock(_mutex);
		if (_state.closed)
		{
			throw spk::Exception("Cannot configure a closed Light::Channel");
		}
		if (limit == _settings.limit)
		{
			return;
		}
		_invalidateLocked();
		_settings.limit = limit;
		_state.resetNext = true;
	}

	float Channel::hysteresis() const
	{
		std::lock_guard lock(_mutex);
		return _settings.hysteresis;
	}

	void Channel::setHysteresis(float hysteresis)
	{
		if (!std::isfinite(hysteresis) || hysteresis < 0.0f)
		{
			throw spk::Exception("Light::Channel hysteresis must be finite and nonnegative");
		}
		std::lock_guard lock(_mutex);
		if (_state.closed)
		{
			throw spk::Exception("Cannot configure a closed Light::Channel");
		}
		if (hysteresis == _settings.hysteresis)
		{
			return;
		}
		_invalidateLocked();
		_settings.hysteresis = hysteresis;
		_state.resetNext = true;
	}

	std::size_t Channel::targetShadowCount() const
	{
		std::lock_guard lock(_mutex);
		return _settings.targetShadowCount;
	}

	void Channel::setTargetShadowCount(std::size_t value)
	{
		std::lock_guard lock(_mutex);
		if (_state.closed || value > _settings.maxShadowCount)
		{
			throw spk::Exception("Light::Channel target shadow count exceeds maximum or Channel is closed");
		}
		if (value != _settings.targetShadowCount)
		{
			_invalidateLocked();
			_settings.targetShadowCount = value;
		}
	}

	std::size_t Channel::maxShadowCount() const
	{
		std::lock_guard lock(_mutex);
		return _settings.maxShadowCount;
	}

	void Channel::setMaxShadowCount(std::size_t value)
	{
		std::lock_guard lock(_mutex);
		if (_state.closed || value < _settings.targetShadowCount)
		{
			throw spk::Exception("Light::Channel max shadow count is below target or Channel is closed");
		}
		if (value != _settings.maxShadowCount)
		{
			_invalidateLocked();
			_settings.maxShadowCount = value;
		}
	}

	float Channel::shadowPriorityTolerance() const
	{
		std::lock_guard lock(_mutex);
		return _settings.shadowPriorityTolerance;
	}

	void Channel::setShadowPriorityTolerance(float value)
	{
		if (!std::isfinite(value) || value < 0.0f || value > 1.0f)
		{
			throw spk::Exception("Light::Channel shadow tolerance must be finite and in [0,1]");
		}
		std::lock_guard lock(_mutex);
		if (_state.closed)
		{
			throw spk::Exception("Cannot configure a closed Light::Channel");
		}
		if (value != _settings.shadowPriorityTolerance)
		{
			_invalidateLocked();
			_settings.shadowPriorityTolerance = value;
		}
	}

	float Channel::shadowSelectionHysteresis() const
	{
		std::lock_guard lock(_mutex);
		return _settings.shadowSelectionHysteresis;
	}

	void Channel::setShadowSelectionHysteresis(float value)
	{
		if (!std::isfinite(value) || value < 0.0f)
		{
			throw spk::Exception("Light::Channel shadow hysteresis must be finite and nonnegative");
		}
		std::lock_guard lock(_mutex);
		if (_state.closed)
		{
			throw spk::Exception("Cannot configure a closed Light::Channel");
		}
		if (value != _settings.shadowSelectionHysteresis)
		{
			_invalidateLocked();
			_settings.shadowSelectionHysteresis = value;
		}
	}

	std::uint64_t Channel::generation() const
	{
		std::lock_guard lock(_mutex);
		return _state.generation;
	}

	std::uint64_t Channel::publishedGeneration() const
	{
		std::lock_guard lock(_mutex);
		return _state.published ? _state.published->generation : 0;
	}

	std::shared_ptr<const Selection> Channel::current() const
	{
		std::lock_guard lock(_mutex);
		return _state.closed || !_state.published || _state.published->generation != _state.generation ? nullptr : _state.published;
	}

	std::shared_ptr<const Selection> Channel::acquire(const Camera3D &camera, std::uint64_t captureOrdinal)
	{
		{
			std::unique_lock lock(_mutex);
			for (;;)
			{
				if (_state.closed)
				{
					throw spk::Exception("Cannot acquire a closed Light::Channel");
				}
				if (_state.published && _state.published->generation == _state.generation)
				{
					return _state.published;
				}
				if (!_state.building)
				{
					_state.building = true;
					break;
				}
				_ready.wait(lock, [this] {
					return _state.closed || !_state.building || (_state.published && _state.published->generation == _state.generation);
				});
			}
		}

		try
		{
			for (;;)
			{
				std::uint64_t observedGeneration;
				std::size_t limit;
				float hysteresis;
				bool resetHistory;
				std::shared_ptr<const Selection> previous;
				std::size_t targetShadowCount;
				std::size_t maxShadowCount;
				float shadowPriorityTolerance;
				float shadowSelectionHysteresis;
				{
					std::lock_guard lock(_mutex);
					if (_state.closed)
					{
						throw spk::Exception("Cannot acquire a closed Light::Channel");
					}
					observedGeneration = _state.generation;
					limit = _settings.limit;
					hysteresis = _settings.hysteresis;
					resetHistory = _state.resetNext;
					previous = _state.published;
					targetShadowCount = _settings.targetShadowCount;
					maxShadowCount = _settings.maxShadowCount;
					shadowPriorityTolerance = _settings.shadowPriorityTolerance;
					shadowSelectionHysteresis = _settings.shadowSelectionHysteresis;
				}

				std::vector<std::uint64_t> history;
				std::vector<std::uint64_t> pointShadowHistory;
				if (previous)
				{
					history.reserve(previous->local.size());
					for (const auto &entry : previous->local)
					{
						history.push_back(entry.registrationOrder);
						if (entry.type == Selection::Type::Point && entry.pointShadowStatus == Selection::Entry::PointShadowStatus::Selected)
						{
							pointShadowHistory.push_back(entry.registrationOrder);
						}
					}
				}

				std::vector<Selection::Entry> candidates;
				{
					// Protect the registry/camera copy against Engine's view registration.
					// Source setters retain the project's existing modify-then-notify policy.
					std::lock_guard engineLock(_host->viewMutex());
					candidates = _host->captureLightCandidates(camera);
				}

				auto fresh = std::make_shared<Selection>();
				fresh->generation = observedGeneration;
				fresh->captureOrdinal = captureOrdinal;
				for (const auto &entry : candidates)
				{
					if (entry.type == Selection::Type::Directional)
					{
						fresh->directional.push_back(entry);
					}
				}
				std::ranges::sort(fresh->directional, {}, &Selection::Entry::registrationOrder);
				fresh->local = Prioritizer::select(std::move(candidates), history, limit, hysteresis, resetHistory);
				selectPointShadows(
					fresh->local,
					pointShadowHistory,
					targetShadowCount,
					maxShadowCount,
					shadowPriorityTolerance,
					shadowSelectionHysteresis);

				{
					// Publication uses the order Engine -> Channel.
					std::lock_guard engineLock(_host->viewMutex());
					std::lock_guard channelLock(_mutex);
					if (_state.closed)
					{
						throw spk::Exception("Cannot publish to a closed Light::Channel");
					}
					if (observedGeneration != _state.generation)
					{
						continue; // No history, admissions or reset marker consumed.
					}

					std::uint64_t nextAdmission = _state.lastAdmission;
					const auto restoreAdmissions = [&](std::vector<Selection::Entry> &entries) {
						for (auto &entry : entries)
						{
							const auto findOld = [&](const std::vector<Selection::Entry> &old) {
								return std::ranges::find_if(old, [&entry](const Selection::Entry &candidate) {
									return candidate.registrationOrder == entry.registrationOrder &&
										   candidate.type == entry.type;
								});
							};
							if (_state.published)
							{
								const auto &old = entry.type == Selection::Type::Directional ? _state.published->directional : _state.published->local;
								const auto it = findOld(old);
								if (it != old.end() &&
									(entry.type != Selection::Type::Point ||
									 (entry.pointShadowStatus == Selection::Entry::PointShadowStatus::Selected &&
									  it->pointShadowStatus == Selection::Entry::PointShadowStatus::Selected) ||
									 (entry.pointShadowStatus != Selection::Entry::PointShadowStatus::Selected &&
									  it->pointShadowStatus != Selection::Entry::PointShadowStatus::Selected)))
								{
									entry.admission = it->admission;
									continue;
								}
							}
							if (nextAdmission == std::numeric_limits<std::uint64_t>::max())
							{
								throw spk::Exception("Light::Channel admission identity exhausted");
							}
							entry.admission = ++nextAdmission;
						}
					};
					restoreAdmissions(fresh->local);
					restoreAdmissions(fresh->directional);

					_state.lastAdmission = nextAdmission;
					_state.published = fresh;
					_state.resetNext = false;
					_state.building = false;
				}
				_ready.notify_all();
				return fresh;
			}
		} catch (...)
		{
			{
				std::lock_guard lock(_mutex);
				_state.building = false;
			}
			_ready.notify_all();
			throw;
		}
	}

	void Channel::invalidate()
	{
		std::lock_guard lock(_mutex);
		if (!_state.closed)
		{
			_invalidateLocked();
		}
	}

	bool Channel::_isShadowAdmissionCurrentLocked(std::uint64_t registrationOrder, std::uint64_t admission) const
	{
		if (_state.closed || !_state.published || _state.published->generation != _state.generation)
		{
			return false;
		}
		const auto matches = [=](const Selection::Entry &entry) {
			return entry.registrationOrder == registrationOrder && entry.admission == admission &&
				   entry.castsShadows &&
				   (entry.type != Selection::Type::Point ||
					entry.pointShadowStatus == Selection::Entry::PointShadowStatus::Selected);
		};
		return std::ranges::any_of(_state.published->local, matches) ||
			   std::ranges::any_of(_state.published->directional, matches);
	}

	const ShadowMap::ResultCollection &Channel::shadowResultCollection() const noexcept
	{
		return _shadowResultCollection;
	}

	bool Channel::publishShadowResult(WindowSurface &surface, ShadowMap::Result::Entry result)
	{
		if (result.registrationOrder == 0 || result.admission == 0 ||
			result.light.registrationOrder != result.registrationOrder ||
			result.light.admission != result.admission || !result.light.castsShadows)
		{
			return false;
		}

		{
			std::lock_guard lock(_mutex);
			if (!_isShadowAdmissionCurrentLocked(result.registrationOrder, result.admission))
			{
				return false;
			}
		}

		// This GPU stream alone produces this Surface's slot. Allocations and
		// the copy/merge take place outside the Channel and dictionary locks.
		const std::uint64_t registrationOrder = result.registrationOrder;
		const std::uint64_t admission = result.admission;
		auto slot = _shadowResultCollection.prepare(surface);
		if (!slot)
		{
			return false;
		}
		auto merged = slot.merge(std::move(result));
		if (!merged)
		{
			return false;
		}

		// The short Channel lock makes final admission/revocation and publication
		// indivisible. No GL operation or dictionary lock is taken here.
		std::lock_guard lock(_mutex);
		if (!_isShadowAdmissionCurrentLocked(registrationOrder, admission) ||
			slot.closed() ||
			surface.lifeCycle() != WindowLifeCycle::Ready)
		{
			return false;
		}
		return slot.publish(std::move(*merged), [this](const ShadowMap::Result::Entry &item) {
			return _isShadowAdmissionCurrentLocked(item.registrationOrder, item.admission);
		});
	}

	std::optional<ShadowMap::Result::Entry> Channel::resolveShadowResult(
		const WindowSurface &surface, const Selection::Entry &capturedLight, std::uint64_t captureOrdinal) const
	{
		if (!capturedLight.castsShadows ||
			(capturedLight.type == Selection::Type::Point &&
			 capturedLight.pointShadowStatus != Selection::Entry::PointShadowStatus::Selected))
		{
			return std::nullopt;
		}
		const auto published = _shadowResultCollection.acquireLatest(surface);
		if (published == nullptr)
		{
			return std::nullopt;
		}
		const auto it = published->entries.find(capturedLight.registrationOrder);
		if (it == published->entries.end())
		{
			return std::nullopt;
		}
		const ShadowMap::Result::Entry &result = it->second;
		if (result.admission != capturedLight.admission ||
			result.captureOrdinal > captureOrdinal ||
			result.light.type != capturedLight.type ||
			!result.depthTexture.valid())
		{
			return std::nullopt;
		}
		std::lock_guard lock(_mutex);
		return _isShadowAdmissionCurrentLocked(result.registrationOrder, result.admission)
				   ? std::optional<ShadowMap::Result::Entry>{result}
				   : std::nullopt;
	}

	bool Channel::isAdmissionCurrent(std::uint64_t registrationOrder, std::uint64_t admission) const
	{
		std::lock_guard lock(_mutex);
		if (_state.closed || !_state.published || _state.published->generation != _state.generation)
		{
			return false;
		}
		const auto matches = [=](const Selection::Entry &entry) {
			return entry.registrationOrder == registrationOrder && entry.admission == admission;
		};
		return std::ranges::any_of(_state.published->local, matches) ||
			   std::ranges::any_of(_state.published->directional, matches);
	}

	bool Channel::isClosed() const
	{
		std::lock_guard lock(_mutex);
		return _state.closed;
	}

	void Channel::close() noexcept
	{
		{
			std::lock_guard lock(_mutex);
			_state.closed = true;
		}
		_ready.notify_all();
	}
}
