#include "application/window.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <utility>

#include "application/input/controller.hpp"
#include "application/input/keyboard.hpp"
#include "application/input/mouse.hpp"
#include "application/widget.hpp"

#include "gpu/rendering/command/clear_render_command.hpp"
#include "gpu/rendering/command/scissor_render_command.hpp"
#include "gpu/rendering/command/viewport_render_command.hpp"

namespace spk
{
	class RootWidget : public Widget
	{
	private:
		spk::Color _backgroundColor{
			.r = 0,
			.g = 0,
			.b = 0,
			.a = 1};

		void _buildRenderSnapshot(spk::RenderSnapshot::Builder &builder)
		{
			const auto appendRootRenderState = [this](spk::RenderPass &pass) {
				pass.emplace<spk::ViewportRenderCommand>(viewRegion().viewport);
				pass.emplace<spk::ScissorRenderCommand>(viewRegion().scissor);
			};

			auto &backgroundPass = builder.renderPass(Widget::BackgroundKey);
			appendRootRenderState(backgroundPass);
			backgroundPass.emplace<spk::ClearRenderCommand>(_backgroundColor, spk::ClearRenderCommand::Mask::All);

			auto &overlayPass = builder.renderPass(Widget::OverlayKey);
			overlayPass.emplace<spk::ClearRenderCommand>(spk::Color{}, spk::ClearRenderCommand::Mask::Depth);

			auto &popupPass = builder.renderPass(Widget::PopupKey);
			appendRootRenderState(popupPass);
			popupPass.emplace<spk::ClearRenderCommand>(spk::Color{}, spk::ClearRenderCommand::Mask::Depth);

			auto &tooltipPass = builder.renderPass(Widget::TooltipKey);
			appendRootRenderState(tooltipPass);
			tooltipPass.emplace<spk::ClearRenderCommand>(spk::Color{}, spk::ClearRenderCommand::Mask::Depth);
		}

	public:
		RootWidget(const std::string &name, Widget *parent) :
			Widget(name, parent)
		{
		}

		void setBackgroundColor(const spk::Color &backgroundColor)
		{
			_backgroundColor = backgroundColor;
		}
	};
	struct Window::State::Impl
	{
		WindowIdentifier windowID;
		std::atomic<LifeCycle> lifeCycle = LifeCycle::Pending;
		std::unique_ptr<RootWidget> root;
		struct Focus
		{
			Widget *widget = nullptr;
			ActivableTrait::DeactivationContract deactivation;
			spk::LifeCycle::DestructionContract destruction;
		};
		std::array<Focus, FocusMode::ChannelCount> focus{};
		spk::Keyboard keyboard;
		spk::Mouse mouse;
		spk::Controller controller;
		spk::Profiler profiler;

		explicit Impl(WindowIdentifier windowID) :
			windowID(std::move(windowID)),
			root(std::make_unique<RootWidget>("/Root widget", nullptr))
		{
			root->activate();
		}

		void forgetFocus(std::size_t index, Widget *expected, bool notify) noexcept
		{
			Widget *&owner = focus[index].widget;
			if (owner != expected)
			{
				return;
			}
			owner = nullptr;
			focus[index].deactivation = {};
			focus[index].destruction = {};
			if (notify && expected != nullptr)
			{
				expected->notifyFocusReleased(static_cast<FocusMode::Channel>(index));
			}
		}
	};

	Window::State::State(const WindowIdentifier &windowID) :
		_impl(std::make_unique<Impl>(windowID))
	{
	}
	Window::State::~State() = default;

	const Window::Identifier &Window::State::identifier() const noexcept
	{
		return _impl->windowID;
	}

	WindowLifeCycle Window::State::lifeCycle() const noexcept
	{
		return _impl->lifeCycle.load();
	}

	Widget *Window::State::focusedWidget(FocusMode::Channel channel) noexcept
	{
		return _impl->focus[static_cast<std::size_t>(channel)].widget;
	}

	const Widget *Window::State::focusedWidget(FocusMode::Channel channel) const noexcept
	{
		return _impl->focus[static_cast<std::size_t>(channel)].widget;
	}

	void Window::State::setBackgroundColor(const spk::Color &backgroundColor)
	{
		_impl->root->setBackgroundColor(backgroundColor);
	}

	void Window::State::takeFocus(FocusMode::Channel channel, Widget *widget)
	{
		if (widget == nullptr)
		{
			return;
		}
		const std::size_t index = static_cast<std::size_t>(channel);
		Widget *&owner = _impl->focus[index].widget;
		if (owner == widget)
		{
			return;
		}
		if (owner != nullptr)
		{
			_impl->forgetFocus(index, owner, true);
		}
		owner = widget;
		try
		{
			_impl->focus[index].deactivation = widget->subscribeToDeactivation([impl = _impl.get(), index, widget]() {
				impl->forgetFocus(index, widget, true);
			});
			_impl->focus[index].destruction = widget->subscribeToDestruction([impl = _impl.get(), index, widget]() {
				impl->forgetFocus(index, widget, false);
			});
		} catch (...)
		{
			_impl->forgetFocus(index, widget, false);
			throw;
		}
		owner->notifyFocusAcquired(channel);
	}

	void Window::State::releaseFocus(FocusMode::Channel channel, Widget *widget) noexcept
	{
		const std::size_t index = static_cast<std::size_t>(channel);
		Widget *&owner = _impl->focus[index].widget;
		if (owner == widget)
		{
			_impl->forgetFocus(index, owner, true);
		}
	}

	void Window::State::clearFocus(FocusMode::Channel channel) noexcept
	{
		const std::size_t index = static_cast<std::size_t>(channel);
		Widget *&owner = _impl->focus[index].widget;
		if (owner != nullptr)
		{
			_impl->forgetFocus(index, owner, true);
		}
	}

	Widget &Window::State::dispatchRoot(FocusMode::Channel channel) noexcept
	{
		Widget *focused = focusedWidget(channel);
		if (focused != nullptr && !focused->resolveInHierarchy([](const Widget &widget) {
				return widget.isActive();
			}))
		{
			_impl->forgetFocus(static_cast<std::size_t>(channel), focused, true);
			focused = nullptr;
		}
		return focused != nullptr ? *focused : *_impl->root;
	}

	void Window::State::markReady() noexcept
	{
		_impl->lifeCycle = LifeCycle::Ready;
	}
	void Window::State::beginRelease() noexcept
	{
		_impl->lifeCycle = LifeCycle::Releasing;
	}
	void Window::State::markReleased() noexcept
	{
		_impl->lifeCycle = LifeCycle::Released;
	}
	Widget &Window::State::root() noexcept
	{
		return *_impl->root;
	}
	const Widget &Window::State::root() const noexcept
	{
		return *_impl->root;
	}
	spk::Keyboard &Window::State::keyboard() noexcept
	{
		return _impl->keyboard;
	}
	const spk::Keyboard &Window::State::keyboard() const noexcept
	{
		return _impl->keyboard;
	}
	spk::Mouse &Window::State::mouse() noexcept
	{
		return _impl->mouse;
	}
	const spk::Mouse &Window::State::mouse() const noexcept
	{
		return _impl->mouse;
	}
	spk::Controller &Window::State::controller() noexcept
	{
		return _impl->controller;
	}
	const spk::Controller &Window::State::controller() const noexcept
	{
		return _impl->controller;
	}
	Profiler &Window::State::profiler() noexcept
	{
		return _impl->profiler;
	}
	const Profiler &Window::State::profiler() const noexcept
	{
		return _impl->profiler;
	}
}
