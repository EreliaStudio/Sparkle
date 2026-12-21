#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <optional>

#include "container/thread_safe_slot.hpp"
#include "engine/light/result.hpp"
#include "gpu/window_surface.hpp"
#include "type/uuid.hpp"

namespace spk::ShadowMap
{
	// Logically owned by one Light::Channel, with a distinct immutable slot for
	// each incarnation of a WindowSurface. Does not create or own native GL objects.
	class ResultCollection final
	{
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
			[[nodiscard]] bool publish(
				Result merged,
				const std::function<bool(const Result::Entry &)> &admissionCurrent);
		};

		ResultCollection();
		ResultCollection(const ResultCollection &) = delete;
		ResultCollection &operator=(const ResultCollection &) = delete;

		// Prepares a slot for a Ready surface and its current incarnation.
		[[nodiscard]] Slot prepare(WindowSurface &surface);

		// Read-only: CPU threads must never become producers of a surface slot.
		[[nodiscard]] std::shared_ptr<const Result> acquireLatest(const WindowSurface &surface) const;
	};
}
