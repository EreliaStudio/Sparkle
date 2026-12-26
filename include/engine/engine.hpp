#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "core/container/thread_safe_slot.hpp"
#include "engine/ecs/simulation.hpp"
#include "engine/rendering/engine_view.hpp"
#include "gpu/rendering/render_snapshot_contributor_trait.hpp"

namespace spk
{
	class RenderCommand;

	class Engine final : public Simulation,
						 public EventDispatcher,
						 public UpdatableByDeviceTrait,
						 public RenderSnapshotContributorTrait,
						 public EngineViewProvider
	{
	public:
		static inline const RenderPass::Key SceneRenderPassKey{"engine.Scene", -100};
		static inline const RenderPass::Key PreSceneRenderPassKey{"engine.PreScene", -200};

	private:
		struct ViewCapture
		{
			std::uint64_t identity;
			std::optional<EngineView::Order> order;
			EngineView::CaptureContext context;
		};

		mutable std::mutex _viewMutex;
		std::vector<std::unique_ptr<EngineView>> _views;
		std::uint64_t _nextViewIdentity = 1;
		std::uint64_t _nextCaptureOrdinal = 0;
		ThreadSafeSlot<RenderSnapshot> _renderSnapshot;

		void _visitEntity(Entity &entity, const std::function<void(EngineView::Contributor &)> &callback) const;
		void _visitObjects(const std::function<void(EngineView::Contributor &)> &callback);
		[[nodiscard]] EngineView *_findView(const std::string &name) const noexcept;
		[[nodiscard]] std::vector<ViewCapture> _captureViews();
		[[nodiscard]] std::unique_ptr<const RenderCommand> _buildViewCommand(const EngineView::CaptureContext &context);
		[[nodiscard]] bool _commitSnapshot(const std::vector<ViewCapture> &views, RenderSnapshot snapshot);
		static void _validateViewPasses(const std::string &name, const RenderSnapshot::Builder &builder);

		[[nodiscard]] bool _isAcceptingEvent() const override;
		void _propagateEvent(const std::function<void(EventDispatcher *)> &callback) override;
		[[nodiscard]] bool _canUpdateByDevice() const override;
		void _afterUpdate(UpdateContext &context, DeviceContext &deviceContext) override;
		[[nodiscard]] bool _canBuildRenderSnapshot() const override;
		void _afterBuildRenderSnapshot(RenderSnapshot::Builder &builder) override;

	public:
		Engine();
		~Engine() override;

		EngineView &addView(std::string name, CameraComponent3D *camera, Vector2UInt resolution, std::optional<EngineView::Order> order = std::nullopt);
		[[nodiscard]] EngineView &view(const std::string &name) override;
		[[nodiscard]] const EngineView &view(const std::string &name) const override;
		[[nodiscard]] std::shared_ptr<EngineView::Output> viewOutput(const std::string &name) const;
		void removeView(const std::string &name);
		void setViewOrder(EngineView &view, std::optional<EngineView::Order> order);
		void refreshRenderSnapshot();
		[[nodiscard]] std::shared_ptr<const RenderSnapshot> latestRenderSnapshot() const noexcept;

		using RenderSnapshotContributorTrait::buildRenderSnapshot;
		using Simulation::updateState;
		using UpdatableByDeviceTrait::updateState;
	};
}
