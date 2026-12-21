#pragma once

#include <functional>
#include <memory>

#include "contract/contract_provider.hpp"
#include "diagnostics/profiler.hpp"
#include "gpu/opengl/gpu_resource.hpp"
#include "gpu/opengl/gpu_resource_collection.hpp"
#include "math/rect2d.hpp"
#include "platform/window.hpp"
#include "platform/window_types.hpp"
#include "type/uuid.hpp"

namespace spk
{
	class WindowSurface
	{
		friend class GPUResource;

	public:
		using Identifier = WindowIdentifier;
		using LifeCycle = WindowLifeCycle;

		class RenderTarget;
		using DestructionContract = ContractProvider<>::Contract;

	private:
		struct Impl;
		std::unique_ptr<Impl> _impl;

	public:
		explicit WindowSurface(const Identifier &windowID);
		WindowSurface(const WindowSurface &) = delete;
		WindowSurface(WindowSurface &&) = delete;
		~WindowSurface();

		WindowSurface &operator=(const WindowSurface &) = delete;
		WindowSurface &operator=(WindowSurface &&) = delete;

		[[nodiscard]] LifeCycle lifeCycle() const noexcept;
		[[nodiscard]] UUID identity() const noexcept;
		void create(const WinAPI::Window &window);
		void destroy();
		void makeCurrent();
		void present();
		[[nodiscard]] DestructionContract subscribeToDestruction(std::function<void()> callback);

		void setGeometry(const spk::Rect2D &geometry) noexcept;
		[[nodiscard]] const spk::Rect2D &geometry() const noexcept;
		[[nodiscard]] RenderTarget defaultRenderTarget();

		[[nodiscard]] GPUResourceCollection &_gpuResources();
		void setProfiler(Profiler *profiler) noexcept;
		[[nodiscard]] Profiler &profiler() noexcept;
	};
}
