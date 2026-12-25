#include "engine/rendering/engine_view.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/base/exception.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs/entity.hpp"
#include "engine/ecs/entity_attachment.hpp"
#include "engine/ecs/services.hpp"
#include "engine/light/scene.hpp"
#include "gpu/rendering/render_context.hpp"

namespace spk
{
	std::shared_ptr<EngineView::Output::Targets> EngineView::Output::acquireTargets(Vector2UInt resolution)
	{
		std::lock_guard lock(_mutex);
		for (const auto &target : _targets)
		{
			if (target.use_count() == 1 && target->resolution == resolution)
			{
				return target;
			}
		}
		std::erase_if(_targets, [&resolution](const auto &target) {
			return target.use_count() == 1 && target->resolution != resolution;
		});
		using Attachment = Framebuffer::RenderAttachment;
		const auto hdr = Attachment::create2D(resolution, Texture::Format::RGBA16F);
		const auto depth = Attachment::create2D(resolution, Texture::Format::Depth24Stencil8);
		const auto accumulation = Attachment::create2D(resolution, Texture::Format::RGBA16F);
		const auto revealage = Attachment::create2D(resolution, Texture::Format::GreyLevel);
		Framebuffer opaque(resolution, std::vector<Texture::Handle>{hdr.texture()}, depth.texture());
		Framebuffer transparent(resolution, std::vector<Texture::Handle>{accumulation.texture(), revealage.texture()}, depth.texture());
		auto target = std::make_shared<Targets>(Targets{resolution, hdr.texture(), depth.texture(), accumulation.texture(), revealage.texture(), opaque.handle(), transparent.handle()});
		_targets.push_back(target);
		return target;
	}

	void EngineView::Output::_discard(WindowSurface *surface) noexcept
	{
		std::lock_guard lock(_mutex);
		_frames.erase(surface);
	}

	void EngineView::Output::publish(WindowSurface &surface, Texture::Handle texture)
	{
		if (!texture)
		{
			throw spk::Exception("Cannot publish an empty EngineView output");
		}
		std::lock_guard lock(_mutex);
		auto &frame = _frames[&surface];
		if (!frame.destruction)
		{
			const std::weak_ptr<Output> weak = weak_from_this();
			frame.destruction = surface.subscribeToDestruction([weak, key = &surface] {
				if (const auto output = weak.lock())
				{
					output->_discard(key);
				}
			});
		}
		frame.texture = std::move(texture);
	}

	Texture::Handle EngineView::Output::latest(WindowSurface &surface) const
	{
		std::lock_guard lock(_mutex);
		if (_detached && _policy == DetachedOutputPolicy::Invalid)
		{
			return {};
		}
		if (_detached && _policy == DetachedOutputPolicy::DefaultTexture)
		{
			return _fallback;
		}
		const auto it = _frames.find(&surface);
		if (_detached && _policy == DetachedOutputPolicy::KeepLastFrame && it == _frames.end())
		{
			throw spk::Exception("EngineView: no last valid frame on this Surface");
		}
		return it == _frames.end() ? Texture::Handle{} : it->second.texture;
	}

	void EngineView::Output::setDetached(bool detached, DetachedOutputPolicy policy, Texture::Handle fallback)
	{
		std::lock_guard lock(_mutex);
		_detached = detached;
		_policy = policy;
		_fallback = std::move(fallback);
	}

	EngineView::Texture::State::State(std::weak_ptr<Output> output) :
		spk::Texture::State(spk::Texture::Target::Texture2D),
		_output(std::move(output))
	{
	}

	std::unique_ptr<GPUResource::State> EngineView::Texture::State::_clone() const
	{
		return std::make_unique<State>(_output);
	}

	void EngineView::Texture::State::_synchronize(GPUResource::Instance &, RenderContext &) const
	{
	}

	void EngineView::Texture::State::_bind(GPUResource::Instance &, RenderContext &context) const
	{
		const auto output = _output.lock();
		if (!output)
		{
			throw spk::Exception("EngineView texture source no longer exists");
		}
		const auto source = output->latest(*context.targetSurface);
		if (!source)
		{
			throw spk::Exception("EngineView texture has no available frame on this Surface");
		}
		source.activate(context);
	}

	EngineView::Texture::Texture(std::weak_ptr<Output> output)
	{
		_setState(std::make_shared<State>(std::move(output)));
	}

	bool EngineView::CaptureContext::isLayerCompatible(const Layers &candidate) const
	{
		if (!layers)
		{
			return true;
		}
		if (layerMask)
		{
			return (*layerMask & NamedMaskRegistry::layers().mask(candidate)).any();
		}
		// Manually constructed contexts can contain names without registered bits.
		// Compare those names directly instead of registering them during a query.
		return std::ranges::any_of(candidate, [this](const std::string &name) {
			return std::ranges::find(*layers, name) != layers->end();
		});
	}

	bool EngineView::CaptureContext::isLayerMaskCompatible(const CategoryMask &candidate) const
	{
		if (!layers)
		{
			return true;
		}
		const auto mask = layerMask ? *layerMask : NamedMaskRegistry::layers().mask(*layers);
		return (mask & candidate).any();
	}

	const EngineView::Layers &EngineView::Contributor::layers() const noexcept
	{
		if (const auto *entity = dynamic_cast<const Entity *>(this); entity != nullptr)
		{
			return entity->layers();
		}
		const auto *attachment = dynamic_cast<const EntityAttachment *>(this);
		if (attachment != nullptr && attachment->owner() != nullptr)
		{
			return attachment->owner()->layers();
		}
		static const Layers empty;
		return empty;
	}

	CategoryMask EngineView::Contributor::effectiveLayerMask() const noexcept
	{
		if (const auto *entity = dynamic_cast<const Entity *>(this); entity != nullptr)
		{
			return entity->layerMask();
		}
		const auto *attachment = dynamic_cast<const EntityAttachment *>(this);
		return attachment != nullptr && attachment->owner() != nullptr ? attachment->owner()->layerMask() : CategoryMask{};
	}

	bool EngineView::Contributor::canContribute() const
	{
		return _canContribute();
	}

	EngineView::EngineView(
		Simulation &simulation,
		Light::Scene &lightScene,
		std::function<void(EngineView &, std::optional<Order>)> setViewOrder,
		std::string name,
		std::uint64_t identity,
		CameraComponent3D *camera,
		Vector2UInt resolution,
		std::optional<Order> order) :
		_simulation(&simulation),
		_channelScene(&lightScene),
		_name(std::move(name)),
		_identity(identity),
		_camera(camera),
		_resolution(resolution),
		_order(order),
		_lightChannel(std::make_shared<Light::Channel>(lightScene)),
		_setViewOrder(std::move(setViewOrder))
	{
		_channelScene->attachChannel(*_lightChannel, _camera != nullptr ? _camera->owner() : nullptr);
		if (_camera != nullptr)
		{
			std::weak_ptr<Light::Channel> weak = _lightChannel;
			_cameraProjectionContract = _camera->subscribeToProjectionEdition([weak] {
				if (const auto channel = weak.lock())
				{
					channel->invalidate();
				}
			});
		}
		_output->setDetached(_camera == nullptr, _detachedOutputPolicy, _fallbackTexture);
	}

	EngineView::CaptureContext EngineView::_capture() const
	{
		CaptureContext context;
		context.name = _name;
		context.output = _output;
		context.identity = _identity;
		context.lightChannel = _lightChannel;
		context.shadowResultCollection = _shadowResultCollection;
		context.resolution = _resolution;
		context.layers = _layers;
		context.layerMask = _layerMask;
		context.backgroundColor = _backgroundColor;
		context.ambientRGB = _ambientLight.contribution();
		context.exposure = _exposure;
		context.targetFPS = _targetFPS;
		context.detachedOutputPolicy = _detachedOutputPolicy;
		context.fallbackTexture = _fallbackTexture;
		context.cameraSnapshot = _camera->captureCamera();
		context.projectionMatrix = context.cameraSnapshot.projectionMatrix();
		context.viewMatrix = context.cameraSnapshot.viewMatrix();
		context.inverseViewMatrix = Matrix4x4::translation(context.cameraSnapshot.position()) * Matrix4x4::rotation(context.cameraSnapshot.rotation());
		context.viewProjectionMatrix = context.projectionMatrix * context.viewMatrix;
		return context;
	}

	EngineView::~EngineView()
	{
		_channelScene->detachChannel(*_lightChannel);
	}

	const std::string &EngineView::name() const noexcept
	{
		return _name;
	}
	std::uint64_t EngineView::identity() const noexcept
	{
		return _identity;
	}
	std::shared_ptr<EngineView::Output> EngineView::output() const noexcept
	{
		return _output;
	}

	const EngineView::Texture &EngineView::texture() const noexcept
	{
		return _texture;
	}

	Light::Channel &EngineView::lightChannel() noexcept
	{
		return *_lightChannel;
	}

	const Light::Channel &EngineView::lightChannel() const noexcept
	{
		return *_lightChannel;
	}

	ShadowMap::ResultCollection &EngineView::shadowResultCollection() noexcept
	{
		return *_shadowResultCollection;
	}

	const ShadowMap::ResultCollection &EngineView::shadowResultCollection() const noexcept
	{
		return *_shadowResultCollection;
	}

	CameraComponent3D *EngineView::camera() const noexcept
	{
		return _camera;
	}
	std::optional<RaycastHit> EngineView::pick(const Vector2Int &pixel, const Rect2D &viewport, const Geometry::BVH::Filter &filter) const
	{
		if (_camera == nullptr)
		{
			return std::nullopt;
		}
		const auto ray = _camera->captureCamera().ray(pixel, viewport);
		if (!ray)
		{
			return std::nullopt;
		}
		auto effective = filter;
		if (!effective.layers && _layerMask)
		{
			effective.layers = _layerMask;
		}
		return spk::services(_simulation)->raycast->cast(*ray, effective);
	}

	void EngineView::setCamera(CameraComponent3D *camera)
	{
		if (_camera == camera)
		{
			return;
		}
		CameraComponent3D::OnProjectionEditionContract subscription;
		if (camera != nullptr)
		{
			std::weak_ptr<Light::Channel> weak = _lightChannel;
			subscription = camera->subscribeToProjectionEdition([weak] {
				if (const auto channel = weak.lock())
				{
					channel->invalidate();
				}
			});
		}
		_cameraProjectionContract = std::move(subscription);
		_camera = camera;
		_channelScene->updateChannelCamera(*_lightChannel, _camera != nullptr ? _camera->owner() : nullptr);
		_output->setDetached(_camera == nullptr, _detachedOutputPolicy, _fallbackTexture);
	}
	void EngineView::detachCamera()
	{
		setCamera(nullptr);
	}
	Vector2UInt EngineView::resolution() const noexcept
	{
		return _resolution;
	}

	void EngineView::setResolution(Vector2UInt resolution)
	{
		if (resolution.x == 0 || resolution.y == 0)
		{
			throw spk::Exception("EngineView [" + _name + "]: resolution must be nonzero");
		}
		_resolution = resolution;
	}

	std::optional<EngineView::Order> EngineView::order() const noexcept
	{
		return _order;
	}

	void EngineView::setOrder(std::optional<Order> order)
	{
		_setViewOrder(*this, order);
	}

	void EngineView::setLayers(Layers layers)
	{
		const auto mask = NamedMaskRegistry::layers().registerNames(layers);
		_layers = std::move(layers);
		_layerMask = mask;
	}

	void EngineView::clearLayerFilter() noexcept
	{
		_layers.reset();
		_layerMask.reset();
	}

	const std::optional<EngineView::Layers> &EngineView::layers() const noexcept
	{
		return _layers;
	}
	EngineView::DetachedOutputPolicy EngineView::detachedOutputPolicy() const noexcept
	{
		return _detachedOutputPolicy;
	}

	void EngineView::setDetachedOutputPolicy(DetachedOutputPolicy policy)
	{
		switch (policy)
		{
		case DetachedOutputPolicy::Invalid:
		case DetachedOutputPolicy::KeepLastFrame:
		case DetachedOutputPolicy::DefaultTexture:
			_detachedOutputPolicy = policy;
			_output->setDetached(_camera == nullptr, _detachedOutputPolicy, _fallbackTexture);
			return;
		}
		throw spk::Exception("EngineView [" + _name + "]: invalid detached output policy");
	}

	void EngineView::setFallbackTexture(Texture::Handle texture) noexcept
	{
		_fallbackTexture = std::move(texture);
		_output->setDetached(_camera == nullptr, _detachedOutputPolicy, _fallbackTexture);
	}
	const Texture::Handle &EngineView::fallbackTexture() const noexcept
	{
		return _fallbackTexture;
	}

	void EngineView::setBackgroundColor(RGB color)
	{
		const auto valid = [](float value) {
			return std::isfinite(value) && value >= 0.0f && value <= 1.0f;
		};
		if (!valid(color.r) || !valid(color.g) || !valid(color.b))
		{
			throw spk::Exception("EngineView [" + _name + "]: invalid background color");
		}
		_backgroundColor = color;
	}

	RGB EngineView::backgroundColor() const noexcept
	{
		return _backgroundColor;
	}

	AmbientLight &EngineView::ambientLight() noexcept
	{
		return _ambientLight;
	}

	const AmbientLight &EngineView::ambientLight() const noexcept
	{
		return _ambientLight;
	}

	void EngineView::setExposure(float exposure)
	{
		if (!std::isfinite(exposure) || exposure <= 0.0f)
		{
			throw spk::Exception("EngineView [" + _name + "]: exposure must be positive and finite");
		}
		_exposure = exposure;
	}

	float EngineView::exposure() const noexcept
	{
		return _exposure;
	}

	void EngineView::setTargetFPS(float fps)
	{
		if (!std::isfinite(fps) || fps <= 0.0f)
		{
			throw spk::Exception("EngineView [" + _name + "]: target FPS must be positive and finite");
		}
		_targetFPS = fps;
	}

	float EngineView::targetFPS() const noexcept
	{
		return _targetFPS;
	}
}
