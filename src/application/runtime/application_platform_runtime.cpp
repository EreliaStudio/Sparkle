#include "application/runtime/application_internal.hpp"

#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace spk
{
	namespace
	{
		spk::Mouse::Button mouseButtonFromKernel(Kernel::Event::MouseButton button) noexcept
		{
			switch (button)
			{
			case Kernel::Event::MouseButton::Right:
				return spk::Mouse::Right;
			case Kernel::Event::MouseButton::Middle:
				return spk::Mouse::Middle;
			default:
				return spk::Mouse::Left;
			}
		}
	}

	Application::PlatformRuntime::PlatformRuntime(
		Kernel::WakeEvent &wakeEvent,
		spk::ThreadSafeFIFO<PlatformRequest>::Consumer platformRequestConsumer,
		spk::ThreadSafeFIFO<EventRecord>::Producer eventRecordProducer,
		spk::ThreadSafeFIFO<RenderRequest>::Producer renderRequestProducer,
		ClosureRequest closureRequest) :
		Runtime("platform"),
		_windowClass(std::string(ClassIdentifier)),
		_wakeEvent(wakeEvent),
		_platformRequestConsumer(std::move(platformRequestConsumer)),
		_eventRecordProducer(std::move(eventRecordProducer)),
		_renderRequestProducer(std::move(renderRequestProducer)),
		_closureRequest(std::move(closureRequest))
	{
	}

	void Application::PlatformRuntime::_createNative(const NativeRegistrationRequest &request)
	{
		const Identifier identifier = request.windowIdentifier;
		request.native->window().create(_windowClass, Kernel::Window::CreationInfo{
			.title = request.configuration.title,
			.x = request.configuration.area.anchor.x,
			.y = request.configuration.area.anchor.y,
			.width = request.configuration.area.size.x,
			.height = request.configuration.area.size.y,
			.messageHandler = [this, identifier](const Kernel::Event::Event &event) {
				return _processEvent(identifier, event);
			}});
		request.native->markReady();
	}

	void Application::PlatformRuntime::_destroyNative(Window::Native &native)
	{
		if (native.lifeCycle() == WindowLifeCycle::Released)
		{
			return;
		}
		native.beginRelease();
		native.window().destroy();
		native.markReleased();
	}

	template <typename TRecord>
	void Application::PlatformRuntime::_publish(const Identifier &identifier, TRecord record)
	{
		record.windowIdentifier = identifier;
		_eventRecordProducer.publish(EventRecord(std::move(record)));
	}

	void Application::PlatformRuntime::_consume(const NativeRegistrationRequest &request)
	{
		append(request.windowIdentifier, request.native);
		_createNative(request);

		const Task<void>::Answer registrationAnswer = request.task->answer();
		auto surfaceCreationContract = registrationAnswer.subscribeToCompletion(
			[this, registrationAnswer, identifier = request.windowIdentifier, native = request.native] {
				if (registrationAnswer.status() == Task<void>::Status::Completed)
				{
					_renderRequestProducer.publish(
						SurfaceCreationRequest{
							.windowIdentifier = identifier,
							.native = native});
				}
			});
		request.task->validate();
	}

	void Application::PlatformRuntime::_consume(const NativeDeletionRequest &request)
	{
		if (!contains(request.windowIdentifier))
		{
			request.task->validate();
			return;
		}
		_destroyNative(object(request.windowIdentifier));
		remove(request.windowIdentifier);

		request.task->validate();
	}

	void Application::PlatformRuntime::_consume(const MousePositionRequest &request)
	{
		if (!contains(request.windowIdentifier))
		{
			request.task->validate();
			return;
		}

		object(request.windowIdentifier).window().setCursorPosition(request.position);
		request.task->validate();
	}

	void Application::PlatformRuntime::_consumeRequests()
	{
		for (auto &request : _platformRequestConsumer.drain())
		{
			std::visit([this](const auto &value) {
				try
				{
					_consume(value);
				} catch (...)
				{
					if (value.task->answer().status() == Task<void>::Status::Pending)
					{
						value.task->fail(std::current_exception());
					}
					throw;
				}
			},
					   request);
		}
	}

	Kernel::Event::Result Application::PlatformRuntime::_processEvent(
		const Identifier &identifier, const Kernel::Event::Event &event)
	{
		std::visit([this, &identifier](const auto &value) {
			using EventType = std::decay_t<decltype(value)>;
			if constexpr (std::is_same_v<EventType, Kernel::Event::WindowResized>)
			{
				const spk::Vector2UInt newSize{
					static_cast<spk::Vector2UInt::value_type>(value.width),
					static_cast<spk::Vector2UInt::value_type>(value.height)};
				_renderRequestProducer.publish(SurfaceResizeRequest{.windowIdentifier = identifier, .newSize = newSize});

				WindowResizedRecord record;
				record.size = newSize;
				_publish(identifier, std::move(record));
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::WindowMoved>)
			{
				_publish(identifier, WindowMovedRecord{});
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::WindowFocusGained>)
			{
				_publish(identifier, WindowFocusGainedRecord{});
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::WindowFocusLost>)
			{
				_publish(identifier, WindowFocusLostRecord{});
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::MouseEntered>)
			{
				_publish(identifier, MouseEnteredRecord{});
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::MouseLeft>)
			{
				_publish(identifier, MouseLeftRecord{});
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::MouseMoved>)
			{
				MouseMovedRecord record;
				record.position = value.position;
				_publish(identifier, std::move(record));
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::MouseWheelScrolled>)
			{
				MouseWheelScrolledRecord record;
				record.value = value.value;
				_publish(identifier, std::move(record));
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::MouseButtonPressed>)
			{
				MouseButtonPressedRecord record;
				record.button = mouseButtonFromKernel(value.button);
				_publish(identifier, std::move(record));
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::MouseButtonReleased>)
			{
				MouseButtonReleasedRecord record;
				record.button = mouseButtonFromKernel(value.button);
				_publish(identifier, std::move(record));
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::MouseButtonDoubleClicked>)
			{
				MouseButtonDoubleClickedRecord record;
				record.button = mouseButtonFromKernel(value.button);
				_publish(identifier, std::move(record));
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::KeyPressed>)
			{
				KeyPressedRecord record;
				record.key = value.key < spk::Keyboard::NbKey ? static_cast<spk::Keyboard::Key>(value.key) : spk::Keyboard::Unknown;
				_publish(identifier, std::move(record));
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::KeyReleased>)
			{
				KeyReleasedRecord record;
				record.key = value.key < spk::Keyboard::NbKey ? static_cast<spk::Keyboard::Key>(value.key) : spk::Keyboard::Unknown;
				_publish(identifier, std::move(record));
			}
			else if constexpr (std::is_same_v<EventType, Kernel::Event::TextInput>)
			{
				TextInputRecord record;
				record.glyph = value.glyph;
				_publish(identifier, std::move(record));
			}
		},
				   event);
		return Kernel::Event::Result::Handled;
	}

	void Application::PlatformRuntime::_pullEvents()
	{
		Kernel::MessageQueue::dispatchPending();
	}

	void Application::PlatformRuntime::consumeIncoming()
	{
		_consumeRequests();
	}

	void Application::PlatformRuntime::prepareCycle()
	{
		_pullEvents();
	}

	void Application::PlatformRuntime::tickOnce(const WindowIdentifier &identifier, Window::Native &native)
	{
		native.window().rethrowPendingException();
		if (!native.window().consumeClosureRequest())
		{
			return;
		}
		_closureRequest(identifier);
	}

	void Application::PlatformRuntime::release(Window::Native &native)
	{
		_destroyNative(native);
	}
}
