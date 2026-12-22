#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

#include "gpu/rendering/window_surface_render_target.hpp"
#include "core/runtime/profiler.hpp"

namespace spk
{
	class RenderContextProgramAccess;
	template <typename TType>
	class Uniform;

	struct RenderContext
	{
	private:
		class ActiveProgram
		{
			friend class RenderContextProgramAccess;
			template <typename TType>
			friend class Uniform;

		private:
			struct LinkedProgram
			{
				std::uint32_t nativeIdentifier = 0;
				std::unordered_map<std::string, int> locations;
			};

			WindowSurface *_surface = nullptr;
			std::weak_ptr<LinkedProgram> _linked;

		public:
			ActiveProgram() = default;
		};

		friend class RenderContextProgramAccess;
		template <typename TType>
		friend class Uniform;

	public:
		// Optional instrumentation of actual render passes, including nested
		// snapshots. The observer is borrowed for the duration of execution.
		class PassObserver
		{
		public:
			virtual ~PassObserver() = default;
			virtual void beforePass(std::string_view name) = 0;
			virtual void afterPass(std::string_view name) = 0;
		};

		PassObserver *passObserver = nullptr;
		WindowSurface *targetSurface;
		Profiler &profiler;
		ActiveProgram _activeProgram{};
		WindowSurface::RenderTarget activeRenderTarget;
		std::unordered_map<std::uint64_t, std::shared_ptr<void>> imageState;

		explicit RenderContext(
			WindowSurface &surface,
			Profiler &profiler = Profiler::defaultProfiler()) :
			targetSurface(&surface),
			profiler(profiler),
			activeRenderTarget(surface.defaultRenderTarget())
		{
		}
	};
}
