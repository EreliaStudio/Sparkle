#include "internal/application_internal.hpp"

#include <utility>
#include <variant>

namespace spk
{
	Application::PlatformRuntime::PlatformRuntime(
		Platform::WakeEvent &wakeEvent,
		spk::ThreadSafeFIFO<PlatformRequest>::Consumer platformRequestConsumer,
		spk::ThreadSafeFIFO<EventRecord>::Producer eventRecordProducer,
		spk::ThreadSafeFIFO<RenderRequest>::Producer renderRequestProducer,
		ClosureRequest closureRequest) :
		Runtime("platform"),
		_wakeEvent(wakeEvent),
		_windowClass(std::string(ClassIdentifier)),
		_platformRequestConsumer(std::move(platformRequestConsumer)),
		_eventRecordProducer(std::move(eventRecordProducer)),
		_renderRequestProducer(std::move(renderRequestProducer)),
		_closureRequest(std::move(closureRequest))
	{
	}

	void Application::PlatformRuntime::_createNative(const NativeRegistrationRequest &request)
	{
		const Identifier identifier = request.windowIdentifier;
		request.native->window().create(_windowClass, Platform::Window::CreationInfo{.title = request.configuration.title, .x = request.configuration.area.anchor.x, .y = request.configuration.area.anchor.y, .width = request.configuration.area.size.x, .height = request.configuration.area.size.y, .messageHandler = [this, identifier](const Platform::WindowEvent &event) {
																						 _applyEvent(identifier, event);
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
		object(request.windowIdentifier).window().setMousePosition(request.position);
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

	void Application::PlatformRuntime::_applyEvent(const Identifier &identifier, const Platform::WindowEvent &event)
	{
		switch (event.type)
		{
		case Platform::WindowEventType::Moved:
			_publish(identifier, WindowMovedRecord{});
			break;
		case Platform::WindowEventType::Resized:
		{
			_renderRequestProducer.publish(SurfaceResizeRequest{.windowIdentifier = identifier, .newSize = event.size});
			WindowResizedRecord record;
			record.size = event.size;
			_publish(identifier, std::move(record));
			break;
		}
		case Platform::WindowEventType::FocusGained:
			_publish(identifier, WindowFocusGainedRecord{});
			break;
		case Platform::WindowEventType::FocusLost:
			_publish(identifier, WindowFocusLostRecord{});
			break;
		case Platform::WindowEventType::MouseEntered:
			_publish(identifier, MouseEnteredRecord{});
			break;
		case Platform::WindowEventType::MouseLeft:
			_publish(identifier, MouseLeftRecord{});
			break;
		case Platform::WindowEventType::MouseMoved:
		{
			MouseMovedRecord record;
			record.position = event.position;
			_publish(identifier, std::move(record));
			break;
		}
		case Platform::WindowEventType::MouseWheelScrolled:
		{
			MouseWheelScrolledRecord record;
			record.value = event.wheel;
			_publish(identifier, std::move(record));
			break;
		}
		case Platform::WindowEventType::MouseButtonPressed:
		{
			MouseButtonPressedRecord record;
			record.button = event.button;
			_publish(identifier, std::move(record));
			break;
		}
		case Platform::WindowEventType::MouseButtonReleased:
		{
			MouseButtonReleasedRecord record;
			record.button = event.button;
			_publish(identifier, std::move(record));
			break;
		}
		case Platform::WindowEventType::MouseButtonDoubleClicked:
		{
			MouseButtonDoubleClickedRecord record;
			record.button = event.button;
			_publish(identifier, std::move(record));
			break;
		}
		case Platform::WindowEventType::KeyPressed:
		{
			KeyPressedRecord record;
			record.key = event.key;
			_publish(identifier, std::move(record));
			break;
		}
		case Platform::WindowEventType::KeyReleased:
		{
			KeyReleasedRecord record;
			record.key = event.key;
			_publish(identifier, std::move(record));
			break;
		}
		case Platform::WindowEventType::TextInput:
		{
			TextInputRecord record;
			record.glyph = event.glyph;
			_publish(identifier, std::move(record));
			break;
		}
		}
	}

	void Application::PlatformRuntime::_pullEvents()
	{
		Platform::MessageQueue::dispatchPending();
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
