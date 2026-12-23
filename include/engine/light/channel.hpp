#pragma once

#include <concepts>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "core/geometry/camera_3d.hpp"
#include "engine/light/prioritizer.hpp"

namespace spk::Light
{
	class ChannelHost
	{
	protected:
		ChannelHost() = default;

	public:
		virtual ~ChannelHost() = default;
		ChannelHost(const ChannelHost &) = delete;
		ChannelHost &operator=(const ChannelHost &) = delete;

		[[nodiscard]] virtual std::mutex &viewMutex() noexcept = 0;
		[[nodiscard]] virtual std::vector<Selection::Entry> captureLightCandidates(const Camera3D &camera) = 0;
	};

	// One Channel belongs to one EngineView. Its published Selection is never mutated.
	// Source mutations use Sparkle's existing modify-then-notify contract: applications
	// must coordinate concurrent mutations and capture of mutable scene objects.
	class Channel final
	{
	public:
		// Holds the channel admission lock while a publisher validates and commits
		// a result derived from the current selection.
		class ShadowAdmissionGuard final
		{
			friend class Channel;

		private:
			const Channel *_channel;
			std::unique_lock<std::mutex> _lock;

			explicit ShadowAdmissionGuard(const Channel &channel);

		public:
			ShadowAdmissionGuard(ShadowAdmissionGuard &&) noexcept = default;
			ShadowAdmissionGuard &operator=(ShadowAdmissionGuard &&) noexcept = default;
			ShadowAdmissionGuard(const ShadowAdmissionGuard &) = delete;
			ShadowAdmissionGuard &operator=(const ShadowAdmissionGuard &) = delete;

			[[nodiscard]] bool isCurrent(std::uint64_t registrationOrder, std::uint64_t admission) const;
		};

	private:
		struct SelectionSettings
		{
			std::size_t limit = 8;
			float hysteresis = 0.10f;
			std::size_t targetShadowCount = 2;
			std::size_t maxShadowCount = 4;
			float shadowPriorityTolerance = 0.10f;
			float shadowSelectionHysteresis = 0.10f;
		};

		struct BuildState
		{
			std::uint64_t generation = 0;
			std::uint64_t lastAdmission = 0;
			std::shared_ptr<const Selection> published;
			bool resetNext = true;
			bool building = false;
			bool closed = false;
		};

		ChannelHost *_host;
		mutable std::mutex _mutex;
		std::condition_variable _ready;
		SelectionSettings _settings;
		BuildState _state;

		[[nodiscard]] bool _isShadowAdmissionCurrentLocked(std::uint64_t registrationOrder, std::uint64_t admission) const;

		void _invalidateLocked();

	public:
		template <typename THost>
			requires std::derived_from<THost, ChannelHost>
		explicit Channel(THost &host) noexcept :
			_host(std::addressof(static_cast<ChannelHost &>(host)))
		{
		}
		~Channel() = default;
		Channel(const Channel &) = delete;
		Channel &operator=(const Channel &) = delete;

		[[nodiscard]] std::size_t limit() const;
		void setLimit(std::size_t limit);
		[[nodiscard]] float hysteresis() const;
		void setHysteresis(float hysteresis);
		[[nodiscard]] std::size_t targetShadowCount() const;
		void setTargetShadowCount(std::size_t value);
		[[nodiscard]] std::size_t maxShadowCount() const;
		void setMaxShadowCount(std::size_t value);
		[[nodiscard]] float shadowPriorityTolerance() const;
		void setShadowPriorityTolerance(float value);
		[[nodiscard]] float shadowSelectionHysteresis() const;
		void setShadowSelectionHysteresis(float value);
		[[nodiscard]] std::uint64_t generation() const;
		[[nodiscard]] std::uint64_t publishedGeneration() const;
		[[nodiscard]] std::shared_ptr<const Selection> current() const;
		[[nodiscard]] std::shared_ptr<const Selection> acquire(const Camera3D &camera, std::uint64_t captureOrdinal);
		[[nodiscard]] bool isAdmissionCurrent(std::uint64_t registrationOrder, std::uint64_t admission) const;
		[[nodiscard]] bool isShadowAdmissionCurrent(std::uint64_t registrationOrder, std::uint64_t admission) const;
		[[nodiscard]] ShadowAdmissionGuard lockShadowAdmissions() const;
		[[nodiscard]] bool isClosed() const;

		// Called by Engine's existing source-edition notifications; no immediate rebuild.
		void invalidate();
		// Called during Engine::removeView while Engine owns its view mutex.
		void close() noexcept;
	};
}
