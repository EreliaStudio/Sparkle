#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "collision/collision_system.hpp"
#include "core/event/event_dispatcher.hpp"
#include "core/window.hpp"
#include "design_pattern/trait/updatable_by_device_trait.hpp"
#include "graphics/color.hpp"
#include "graphics/opengl/framebuffer.hpp"
#include "graphics/opengl/texture.hpp"
#include "light/channel.hpp"
#include "math/camera_3d.hpp"
#include "math/matrix.hpp"
#include "math/vector2.hpp"
#include "rendering/engine/ambient_light.hpp"
#include "rendering/engine/camera_component3d.hpp"
#include "rendering/render_snapshot.hpp"

namespace spk
{
	class Engine;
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

		// Captured on the owner thread together with the view camera.
		// Physical picking is independent of visual layer filtering.
		struct PickingFrame
		{
			std::uint64_t viewIdentity;
			std::uint64_t captureOrdinal;
			Vector2UInt resolution;
			Camera3D camera;
			CollisionSystem::View collision;

			[[nodiscard]] CollisionSystem::RaycastResult pick(const Vector2Int &pixel, const Rect2D &displayedViewport, const CollisionSystem::Filter &filter = {}) const;
		};

		class Output final : public std::enable_shared_from_this<Output>
		{
		public:
			struct PublishedFrame
			{
				Texture::Handle texture;
				std::shared_ptr<const PickingFrame> picking;
			};

			struct Targets
			{
				Vector2UInt resolution;
				Texture::Handle hdr;
				Texture::Handle depth;
				Texture::Handle accumulation;
				Texture::Handle revealage;
				Framebuffer::Handle opaque;
				Framebuffer::Handle transparent;
			};

		private:
			struct SurfaceFrame
			{
				PublishedFrame frame;
				Window::Surface::DestructionContract destruction;
			};

			mutable std::mutex _mutex;
			std::unordered_map<Window::Surface *, SurfaceFrame> _frames;
			std::vector<std::shared_ptr<Targets>> _targets;
			DetachedOutputPolicy _policy = DetachedOutputPolicy::Invalid;
			Texture::Handle _fallback;
			bool _detached = false;

			void _discard(Window::Surface *surface) noexcept;

		public:
			[[nodiscard]] std::shared_ptr<Targets> acquireTargets(Vector2UInt resolution);
			void publish(Window::Surface &surface, Texture::Handle texture, std::shared_ptr<const PickingFrame> picking = {});
			[[nodiscard]] PublishedFrame latestFrame(Window::Surface &surface) const;
			[[nodiscard]] Texture::Handle latest(Window::Surface &surface) const;
			void setDetached(bool detached, DetachedOutputPolicy policy, Texture::Handle fallback);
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
			std::shared_ptr<ShadowMap::PointBudget> pointShadowBudget;
			Vector2UInt resolution{};
			Camera3D cameraSnapshot;
			bool pickingEnabled = false;
			std::shared_ptr<const PickingFrame> pickingFrame;
			Matrix4x4 projectionMatrix{};
			Matrix4x4 viewMatrix{};
			Matrix4x4 inverseViewMatrix{};
			Matrix4x4 viewProjectionMatrix{};
			std::optional<Layers> layers;
			RGB backgroundColor{};
			RGB ambientRGB{};
			float exposure = 1.0f;
			float targetFPS = 60.0f;
			DetachedOutputPolicy detachedOutputPolicy = DetachedOutputPolicy::Invalid;
			Texture::Handle fallbackTexture;

			[[nodiscard]] bool isLayerCompatible(const Layers &candidate) const;
		};

		class Contributor : public EventDispatcher, public UpdatableByDeviceTrait
		{
		private:
			Layers _layers;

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

			void setLayers(Layers layers);
			[[nodiscard]] const Layers &layers() const noexcept;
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

		Engine *_engine;
		const std::string _name;
		const std::uint64_t _identity;
		CameraComponent3D *_camera;
		CameraComponent3D::OnProjectionEditionContract _cameraProjectionContract;
		Vector2UInt _resolution;
		std::optional<Order> _order;
		std::optional<Layers> _layers;
		DetachedOutputPolicy _detachedOutputPolicy = DetachedOutputPolicy::Invalid;
		Texture::Handle _fallbackTexture;
		RGB _backgroundColor{};
		AmbientLight _ambientLight;
		std::shared_ptr<Light::Channel> _lightChannel;
		std::shared_ptr<Output> _output = std::make_shared<Output>();
		Texture _texture{_output};
		float _exposure = 1.0f;
		float _targetFPS = 60.0f;
		bool _pickingEnabled = false;

		EngineView(Engine &engine, std::string name, std::uint64_t identity, CameraComponent3D *camera, Vector2UInt resolution, std::optional<Order> order);
		[[nodiscard]] CaptureContext _capture() const;

	public:
		~EngineView() = default;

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
		[[nodiscard]] CameraComponent3D *camera() const noexcept;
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
		// Opt in to collision captures; ordinary rendering has no added query cost.
		void setPickingEnabled(bool enabled) noexcept;
		[[nodiscard]] bool pickingEnabled() const noexcept;
		void setTargetFPS(float fps);
		[[nodiscard]] float targetFPS() const noexcept;
	};
}
