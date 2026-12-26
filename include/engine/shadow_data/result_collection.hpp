#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

#include "core/container/thread_safe_slot.hpp"
#include "engine/shadow_data/result.hpp"
#include "gpu/opengl/window_surface.hpp"
#include "core/base/uuid.hpp"

namespace spk::ShadowMap
{
	// Per-view collection of immutable shadow results, with a distinct slot for
	// each incarnation of a WindowSurface. Does not create or own native GL
	// objects and never validates Light admissions itself: callers supply the
	// admission source (normally Light::Channel) explicitly.
	class ResultCollection final
	{
	public:
		using AdmissionPredicate = std::function<bool(std::uint64_t registrationOrder, std::uint64_t admission)>;

	private:
		struct Entry;
		struct State;

		std::shared_ptr<State> _state;

		[[nodiscard]] std::shared_ptr<Entry> _find(const WindowSurface &surface) const;
		[[nodiscard]] std::shared_ptr<Entry> _getOrCreate(WindowSurface &surface);

	public:
		// A prepared slot owns the collection entry for one publication attempt.
		// The GPU render stream merges and commits results through this handle;
		// dictionary and slot internals stay private to ResultCollection.
		class Slot final
		{
			friend class ResultCollection;

		private:
			std::shared_ptr<Entry> _entry;

			explicit Slot(std::shared_ptr<Entry> entry) noexcept;

		public:
			Slot() noexcept = default;

			[[nodiscard]] explicit operator bool() const noexcept
			{
				return _entry != nullptr;
			}
			[[nodiscard]] bool closed() const noexcept;
			[[nodiscard]] std::shared_ptr<const Result> latest() const noexcept;
			[[nodiscard]] std::optional<Result> merge(Result::Entry result) const;
			[[nodiscard]] bool publish(Result merged, const AdmissionPredicate &admissionCurrent);
		};

		ResultCollection();
		ResultCollection(const ResultCollection &) = delete;
		ResultCollection &operator=(const ResultCollection &) = delete;

		// Prepares a slot for a Ready surface and its current incarnation.
		[[nodiscard]] Slot prepare(WindowSurface &surface);

		// Read-only: CPU threads must never become producers of a surface slot.
		[[nodiscard]] std::shared_ptr<const Result> acquireLatest(const WindowSurface &surface) const;

		// Publishes one result if the admission source still admits it. The source
		// exposes lockShadowAdmissions(), returning a guard with isCurrent(order, admission).
		// Candidate merging runs outside the admission lock; final admission
		// validation, stale-entry pruning and slot publication are indivisible.
		template <typename TAdmissionSource>
			requires requires(const TAdmissionSource &source) {
				source.lockShadowAdmissions().isCurrent(std::uint64_t{}, std::uint64_t{});
			}
		[[nodiscard]] bool publishShadowResult(
			WindowSurface &surface,
			Result::Entry result,
			const TAdmissionSource &admission)
		{
			if (result.registrationOrder == 0 || result.admission == 0 ||
				result.light.registrationOrder != result.registrationOrder ||
				result.light.admission != result.admission || !result.light.castsShadows)
			{
				return false;
			}

			{
				auto guard = admission.lockShadowAdmissions();
				if (!guard.isCurrent(result.registrationOrder, result.admission))
				{
					return false;
				}
			}

			auto slot = prepare(surface);
			if (!slot)
			{
				return false;
			}
			auto merged = slot.merge(std::move(result));
			if (!merged)
			{
				return false;
			}

			// Hold the admission guard across final validation and publication so
			// revocation cannot race the committed result.
			auto guard = admission.lockShadowAdmissions();
			if (!guard.isCurrent(result.registrationOrder, result.admission) ||
				slot.closed() ||
				surface.lifeCycle() != WindowLifeCycle::Ready)
			{
				return false;
			}
			return slot.publish(std::move(*merged), [&guard](std::uint64_t registrationOrder, std::uint64_t admissionId) {
				return guard.isCurrent(registrationOrder, admissionId);
			});
		}

		// Historical snapshots may use only admitted, non-future results.
		[[nodiscard]] std::optional<Result::Entry> resolveShadowResult(
			const WindowSurface &surface,
			const Light::Selection::Entry &capturedLight,
			std::uint64_t captureOrdinal,
			const AdmissionPredicate &admissionCurrent) const;

		template <typename TAdmissionSource>
			requires requires(const TAdmissionSource &source) {
				source.isShadowAdmissionCurrent(std::uint64_t{}, std::uint64_t{});
			}
		[[nodiscard]] std::optional<Result::Entry> resolveShadowResult(
			const WindowSurface &surface,
			const Light::Selection::Entry &capturedLight,
			std::uint64_t captureOrdinal,
			const TAdmissionSource &admission) const
		{
			return resolveShadowResult(
				surface,
				capturedLight,
				captureOrdinal,
				AdmissionPredicate{[&admission](std::uint64_t registrationOrder, std::uint64_t admissionId) {
					return admission.isShadowAdmissionCurrent(registrationOrder, admissionId);
				}});
		}
	};
}
