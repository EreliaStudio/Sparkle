#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "application/event/event_dispatcher.hpp"
#include "core/base/color.hpp"
#include "core/container/named_mask.hpp"
#include "core/geometry/camera_3d.hpp"
#include "core/math/matrix.hpp"
#include "core/math/vector2.hpp"
#include "core/patterns/trait/updatable_by_device_trait.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs/constants.hpp"
#include "engine/ecs/simulation.hpp"
#include "engine/light/channel.hpp"
#include "engine/rendering/ambient_light.hpp"
#include "engine/rendering/camera_component3d.hpp"
#include "engine/shadow_data/result_collection.hpp"
#include "gpu/opengl/framebuffer.hpp"
#include "gpu/opengl/texture.hpp"
#include "gpu/rendering/render_snapshot.hpp"
#include "gpu/opengl/window_surface.hpp"

namespace spk
{
	class EngineView;

	class EngineViewProvider
	{
	protected:
		EngineViewProvider() = default;

	public:
		virtual ~EngineViewProvider() = default;
		EngineViewProvider(const EngineViewProvider &) = delete;
		EngineViewProvider &operator=(const EngineViewProvider &) = delete;

		[[nodiscard]] virtual EngineView &view(const std::string &name) = 0;
		[[nodiscard]] virtual const EngineView &view(const std::string &name) const = 0;
	};

	namespace ShadowMap
	{
		class PointBudget;
	}

	class EngineView final
	{
	public:
		using Layers = std::vector<std::string>;
		using Order = RenderPass::Order;

		enum class DetachedOutputPolicy
		{
			Invalid,
			KeepLastFrame,
			DefaultTexture
		};

		class Output final : public std::enable_shared_from_this<Output>
		{
		public:
			struct Targets
			{
				Vector2UInt resolution;
				spk::Texture::Handle hdr;
				spk::Texture::Handle depth;
				spk::Texture::Handle accumulation;
				spk::Texture::Handle revealage;
				Framebuffer::Handle opaque;
				Framebuffer::Handle transparent;
			};

		private:
			struct SurfaceFrame
			{
				spk::Texture::Handle texture;
				WindowSurface::DestructionContract destruction;
			};

			mutable std::mutex _mutex;
			std::unordered_map<WindowSurface *, SurfaceFrame> _frames;
			std::vector<std::shared_ptr<Targets>> _targets;
			DetachedOutputPolicy _policy = DetachedOutputPolicy::Invalid;
			spk::Texture::Handle _fallback;
			bool _detached = false;

			void _discard(WindowSurface *surface) noexcept;

		public:
			[[nodiscard]] std::shared_ptr<Targets> acquireTargets(Vector2UInt resolution);
			void publish(WindowSurface &surface, spk::Texture::Handle texture);
			[[nodiscard]] spk::Texture::Handle latest(WindowSurface &surface) const;
			void setDetached(bool detached, DetachedOutputPolicy policy, spk::Texture::Handle fallback);
		};

		class Texture final : public spk::Texture
		{
		private:
			class State final : public spk::Texture::State
			{
			private:
				std::weak_ptr<Output> _output;

				[[nodiscard]] std::unique_ptr<GPUResource::State> _clone() const override;
				void _synchronize(GPUResource::Instance &, RenderContext &) const override;
				void _bind(GPUResource::Instance &, RenderContext &context) const override;

			public:
				explicit State(std::weak_ptr<Output> output);
			};

		public:
			explicit Texture(std::weak_ptr<Output> output);
		};

		struct CaptureContext
		{
			std::string name;
			std::shared_ptr<Output> output;
			std::uint64_t identity = 0;
			std::uint64_t captureOrdinal = 0;
			std::shared_ptr<Light::Channel> lightChannel;
			std::shared_ptr<const Light::Selection> lightSelection;
			std::shared_ptr<ShadowMap::ResultCollection> shadowResultCollection;
			std::shared_ptr<ShadowMap::PointBudget> pointShadowBudget;
			Vector2UInt resolution{};
			Camera3D cameraSnapshot;
			Matrix4x4 projectionMatrix{};
			Matrix4x4 viewMatrix{};
			Matrix4x4 inverseViewMatrix{};
			Matrix4x4 viewProjectionMatrix{};
			std::optional<Layers> layers;
			std::optional<CategoryMask> layerMask;
			RGB backgroundColor{};
			RGB ambientRGB{};
			float exposure = SimulationConstants::DefaultViewExposure;
			float targetFPS = SimulationConstants::DefaultViewTargetFPS;
			DetachedOutputPolicy detachedOutputPolicy = DetachedOutputPolicy::Invalid;
			Texture::Handle fallbackTexture;

			[[nodiscard]] bool isLayerCompatible(const Layers &candidate) const;
			[[nodiscard]] bool isLayerMaskCompatible(const CategoryMask &candidate) const;
		};

		class Contributor : public EventDispatcher, public UpdatableByDeviceTrait
		{
		protected:
			[[nodiscard]] bool _isAcceptingEvent() const override
			{
				return true;
			}
			void _propagateEvent(const std::function<void(EventDispatcher *)> &) override
			{
			}
			[[nodiscard]] virtual bool _canContribute() const
			{
				return true;
			}

		public:
			virtual ~Contributor() = default;

			[[nodiscard]] virtual const Layers &layers() const noexcept;
			[[nodiscard]] virtual CategoryMask effectiveLayerMask() const noexcept;
			[[nodiscard]] bool canContribute() const;
			// Prepare shared scene state before any contributor captures draw commands.
			virtual void prepareViewRenderSnapshot(const CaptureContext &)
			{
			}
			virtual void buildViewRenderSnapshot(RenderSnapshot::Builder &, const CaptureContext &)
			{
			}
		};

		static inline const RenderPass::Key ShadowPassKey{"sparkle.engineview.shadow", -1000000};
		static inline const RenderPass::Key SkyboxPassKey{"sparkle.engineview.skybox", -1};
		static inline const RenderPass::Key OpaquePassKey{"sparkle.engineview.opaque", 0};
		static inline const RenderPass::Key WBOITPassKey{"sparkle.engineview.wboit", 1000000};
		static inline const RenderPass::Key CompositionPassKey{"sparkle.engineview.composition", 2000000};

	private:
		friend class Engine;

		Simulation *_simulation;
		Light::Scene *_channelScene;
		const std::string _name;
		const std::uint64_t _identity;
		CameraComponent3D *_camera;
		CameraComponent3D::OnProjectionEditionContract _cameraProjectionContract;
		Vector2UInt _resolution;
		std::optional<Order> _order;
		std::optional<Layers> _layers;
		std::optional<CategoryMask> _layerMask;
		DetachedOutputPolicy _detachedOutputPolicy = DetachedOutputPolicy::Invalid;
		Texture::Handle _fallbackTexture;
		RGB _backgroundColor{};
		AmbientLight _ambientLight;
		std::shared_ptr<Light::Channel> _lightChannel;
		std::shared_ptr<ShadowMap::ResultCollection> _shadowResultCollection = std::make_shared<ShadowMap::ResultCollection>();
		std::shared_ptr<Output> _output = std::make_shared<Output>();
		Texture _texture{_output};
		float _exposure = SimulationConstants::DefaultViewExposure;
		float _targetFPS = SimulationConstants::DefaultViewTargetFPS;
		std::function<void(EngineView &, std::optional<Order>)> _setViewOrder;

		EngineView(
			Simulation &simulation,
			Light::Scene &lightScene,
			std::function<void(EngineView &, std::optional<Order>)> setViewOrder,
			std::string name,
			std::uint64_t identity,
			CameraComponent3D *camera,
			Vector2UInt resolution,
			std::optional<Order> order);
		[[nodiscard]] CaptureContext _capture() const;

	public:
		~EngineView();

		EngineView(const EngineView &) = delete;
		EngineView &operator=(const EngineView &) = delete;
		EngineView(EngineView &&) = delete;
		EngineView &operator=(EngineView &&) = delete;

		[[nodiscard]] const std::string &name() const noexcept;
		[[nodiscard]] std::uint64_t identity() const noexcept;
		[[nodiscard]] std::shared_ptr<Output> output() const noexcept;
		[[nodiscard]] const Texture &texture() const noexcept;
		[[nodiscard]] Light::Channel &lightChannel() noexcept;
		[[nodiscard]] const Light::Channel &lightChannel() const noexcept;
		[[nodiscard]] ShadowMap::ResultCollection &shadowResultCollection() noexcept;
		[[nodiscard]] const ShadowMap::ResultCollection &shadowResultCollection() const noexcept;
		[[nodiscard]] CameraComponent3D *camera() const noexcept;
		// Uses the current captured camera pose, not the last presented frame.
		[[nodiscard]] std::optional<RaycastHit> pick(const Vector2Int &pixel, const Rect2D &viewport, const Geometry::BVH::Filter &filter = {}) const;
		void setCamera(CameraComponent3D *camera);
		void detachCamera();
		[[nodiscard]] Vector2UInt resolution() const noexcept;
		void setResolution(Vector2UInt resolution);
		[[nodiscard]] std::optional<Order> order() const noexcept;
		void setOrder(std::optional<Order> order);
		void setLayers(Layers layers);
		void clearLayerFilter() noexcept;
		[[nodiscard]] const std::optional<Layers> &layers() const noexcept;
		[[nodiscard]] DetachedOutputPolicy detachedOutputPolicy() const noexcept;
		void setDetachedOutputPolicy(DetachedOutputPolicy policy);
		void setFallbackTexture(Texture::Handle texture) noexcept;
		[[nodiscard]] const Texture::Handle &fallbackTexture() const noexcept;
		void setBackgroundColor(RGB color);
		[[nodiscard]] RGB backgroundColor() const noexcept;
		[[nodiscard]] AmbientLight &ambientLight() noexcept;
		[[nodiscard]] const AmbientLight &ambientLight() const noexcept;
		void setExposure(float exposure);
		[[nodiscard]] float exposure() const noexcept;
		void setTargetFPS(float fps);
		[[nodiscard]] float targetFPS() const noexcept;
	};
}
