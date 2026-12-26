#pragma once

#include "application/application.hpp"
#include "core/base/exception.hpp"

#include <atomic>
#include <chrono>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "application/runtime/platform_request.hpp"
#include "application/event/record.hpp"
#include "application/runtime/render_request.hpp"
#include "application/runtime/update_request.hpp"
#include "application/window.hpp"
#include "core/container/thread_safe_fifo.hpp"
#include "core/container/thread_safe_slot.hpp"
#include "core/runtime/update_context.hpp"
#include "gpu/rendering/render_snapshot.hpp"
#include "gpu/opengl/window_surface.hpp"
#include "kernel/window_types.hpp"
#include "kernel/event/message_queue.hpp"
#include "kernel/event/wake_event.hpp"
#include "kernel/window.hpp"

namespace spk
{
	class PlatformRequestProducer
	{
	private:
		spk::ThreadSafeFIFO<PlatformRequest>::Producer _producer;
		Kernel::WakeEvent &_wakeEvent;

	public:
		PlatformRequestProducer(
			spk::ThreadSafeFIFO<PlatformRequest>::Producer producer,
			Kernel::WakeEvent &wakeEvent) :
			_producer(std::move(producer)),
			_wakeEvent(wakeEvent)
		{
		}

		void publish(PlatformRequest request)
		{
			_producer.publish(std::move(request));
			_wakeEvent.notify();
		}
	};

	struct Application::Channels
	{
		spk::ThreadSafeFIFO<EventRecord>::Endpoints eventRecords;
		spk::ThreadSafeFIFO<PlatformRequest>::Endpoints platformRequests;
		spk::ThreadSafeFIFO<UpdateRequest>::Endpoints updateRequests;
		spk::ThreadSafeFIFO<RenderRequest>::Endpoints renderRequests;

		Channels();
	};

	template <typename TType>
	class Application::Runtime
	{
	protected:
		using Identifier = WindowIdentifier;
		using Pointer = std::shared_ptr<TType>;
		using Collection = std::unordered_map<Identifier, Pointer>;

	private:
		Collection _registeredObjects;
		std::string_view _name;

	protected:
		void append(const Identifier &identifier, Pointer object)
		{
			auto [it, inserted] = _registeredObjects.emplace(identifier, std::move(object));
			if (!inserted)
			{
				throw std::logic_error("An object is already registered for window [" + identifier + "]");
			}
		}

		void remove(const Identifier &identifier)
		{
			_registeredObjects.erase(identifier);
		}
		[[nodiscard]] bool contains(const Identifier &identifier) const
		{
			return _registeredObjects.contains(identifier);
		}

		[[nodiscard]] TType *tryGet(const Identifier &identifier)
		{
			auto it = _registeredObjects.find(identifier);
			return it != _registeredObjects.end() ? it->second.get() : nullptr;
		}

		[[nodiscard]] TType &object(const Identifier &identifier)
		{
			return *_registeredObjects.at(identifier);
		}
		virtual void consumeIncoming() = 0;
		virtual void prepareCycle()
		{
		}
		virtual void tickOnce(const Identifier &identifier, TType &object) = 0;
		virtual void finishCycle()
		{
		}
		virtual void release(TType &)
		{
		}

	public:
		explicit Runtime(std::string_view name) :
			_name(name)
		{
		}

		virtual ~Runtime() = default;

		void executeOnce()
		{
			try
			{
				consumeIncoming();
				prepareCycle();
			} catch (...)
			{
				throw spk::Exception(
					"Exception while preparing " + std::string(_name) + " runtime",
					std::current_exception());
			}
			for (auto &[identifier, object] : _registeredObjects)
			{
				try
				{
					tickOnce(identifier, *object);
				} catch (...)
				{
					throw spk::Exception(
						"Exception in " + std::string(_name) + " runtime for window [" + identifier + "]",
						std::current_exception());
				}
			}
			try
			{
				finishCycle();
			} catch (...)
			{
				throw spk::Exception(
					"Exception while finishing " + std::string(_name) + " runtime cycle",
					std::current_exception());
			}
		}

		void shutdown()
		{
			for (auto &[identifier, object] : _registeredObjects)
			{
				try
				{
					release(*object);
				} catch (...)
				{
					throw spk::Exception(
						"Exception while releasing window [" + identifier + "] from " + std::string(_name) + " runtime",
						std::current_exception());
				}
			}
			_registeredObjects.clear();
		}
	};

	class Application::PlatformRuntime final : public Runtime<Window::Native>
	{
	private:
		using ClosureRequest = std::function<void(const WindowIdentifier &)>;
		static constexpr std::string_view ClassIdentifier = "sparkle.class";

		Kernel::Window::Class _windowClass;
		Kernel::WakeEvent &_wakeEvent;
		spk::ThreadSafeFIFO<PlatformRequest>::Consumer _platformRequestConsumer;
		spk::ThreadSafeFIFO<EventRecord>::Producer _eventRecordProducer;
		spk::ThreadSafeFIFO<RenderRequest>::Producer _renderRequestProducer;
		ClosureRequest _closureRequest;

		void _createNative(const NativeRegistrationRequest &request);
		void _destroyNative(Window::Native &native);

		template <typename TRecord>
		void _publish(const Identifier &identifier, TRecord record);

		void _consume(const NativeRegistrationRequest &request);
		void _consume(const NativeDeletionRequest &request);
		void _consume(const MousePositionRequest &request);
		void _consumeRequests();
		[[nodiscard]] Kernel::Event::Result _processEvent(const Identifier &identifier, const Kernel::Event::Event &event);
		void _pullEvents();

	protected:
		void consumeIncoming() override;
		void prepareCycle() override;
		void tickOnce(const WindowIdentifier &identifier, Window::Native &native) override;
		void release(Window::Native &native) override;

	public:
		PlatformRuntime(
			Kernel::WakeEvent &wakeEvent,
			spk::ThreadSafeFIFO<PlatformRequest>::Consumer platformRequestConsumer,
			spk::ThreadSafeFIFO<EventRecord>::Producer eventRecordProducer,
			spk::ThreadSafeFIFO<RenderRequest>::Producer renderRequestProducer,
			ClosureRequest closureRequest);

		void waitForActivity()
		{
			Kernel::MessageQueue::waitForActivity(_wakeEvent);
		}
	};

	class Application::UpdateRuntime final : public Runtime<Window::State>
	{
	private:
		struct RenderSnapshotEntry
		{
			spk::ThreadSafeSlot<spk::RenderSnapshot>::Producer producer;
			std::shared_ptr<std::atomic_bool> isRequested;
		};

		PlatformRequestProducer _platformRequestProducer;
		spk::ThreadSafeFIFO<EventRecord>::Consumer _eventRecordConsumer;
		spk::ThreadSafeFIFO<UpdateRequest>::Consumer _updateRequestConsumer;
		std::unordered_map<WindowIdentifier, RenderSnapshotEntry> _renderSnapshotEntries;
		std::chrono::steady_clock::time_point _startTime;
		std::chrono::steady_clock::time_point _currentTime;
		std::optional<std::chrono::steady_clock::time_point> _lastTime;
		std::chrono::steady_clock::duration _deltaTime = std::chrono::steady_clock::duration::zero();
		Profiler::TimeMeasurement *_updateFrameDuration = nullptr;
		Profiler::TimeMeasurement *_buildRenderSnapshotFrameDuration = nullptr;

		void _registerSnapshotProducer(
			const WindowIdentifier &identifier,
			spk::ThreadSafeSlot<spk::RenderSnapshot>::Producer producer,
			std::shared_ptr<std::atomic_bool> isRequested);

		template <typename TEvent>
		void _applyFocusChanges(const TEvent &event, Window::State &state);

		template <typename TRecord>
		void _dispatch(const TRecord &record, Window::State &state);

		template <typename TRecord>
		void _dispatchMouse(const TRecord &record, Window::State &state);

		template <typename TRecord>
		void _dispatchKeyboard(const TRecord &record, Window::State &state);

		template <typename TRecord>
		[[nodiscard]] Window::State *_state(const TRecord &record);

		void _consume(const WindowResizedRecord &record);
		void _consume(const WindowMovedRecord &record);
		void _consume(const WindowFocusGainedRecord &record);
		void _consume(const WindowFocusLostRecord &record);
		void _consume(const MouseEnteredRecord &record);
		void _consume(const MouseLeftRecord &record);
		void _consume(const MouseMovedRecord &record);
		void _consume(const MouseWheelScrolledRecord &record);
		void _consume(const MouseButtonPressedRecord &record);
		void _consume(const MouseButtonReleasedRecord &record);
		void _consume(const MouseButtonDoubleClickedRecord &record);
		void _consume(const KeyPressedRecord &record);
		void _consume(const KeyReleasedRecord &record);
		void _consume(const TextInputRecord &record);
		void _consume(const EventRecord &event);
		void _consume(const StateRegistrationRequest &request);
		void _consume(const StateDeletionRequest &request);
		void _consumeEvents();
		void _consumeRequests();
		void _resetInput(Window::State &state);
		void _updateState(Window::State &state, UpdateContext &context);
		[[nodiscard]] spk::RenderSnapshot _buildRenderSnapshot(const WindowIdentifier &identifier, Window::State &state);
		void _publishSnapshot(const WindowIdentifier &identifier, spk::RenderSnapshot &&snapshot);
		bool _consumeSnapshotRequest(const WindowIdentifier &identifier);

	protected:
		void consumeIncoming() override;
		void prepareCycle() override;
		void tickOnce(const WindowIdentifier &identifier, Window::State &state) override;
		void finishCycle() override;
		void release(Window::State &state) override;

	public:
		UpdateRuntime(
			Kernel::WakeEvent &wakeEvent,
			spk::ThreadSafeFIFO<PlatformRequest>::Producer platformRequestProducer,
			spk::ThreadSafeFIFO<EventRecord>::Consumer eventRecordConsumer,
			spk::ThreadSafeFIFO<UpdateRequest>::Consumer updateRequestConsumer);
	};

	class Application::RenderRuntime final : public Runtime<WindowSurface>
	{
	private:
		struct RenderSnapshotEntry
		{
			spk::ThreadSafeSlot<spk::RenderSnapshot>::Consumer consumer;
			std::shared_ptr<std::atomic_bool> isRequested;
			spk::ThreadSafeSlot<spk::RenderSnapshot>::pointer lastRenderedSnapshot;
		};

		PlatformRequestProducer _platformRequestProducer;
		spk::ThreadSafeFIFO<RenderRequest>::Consumer _renderRequestConsumer;
		std::unordered_map<WindowIdentifier, RenderSnapshotEntry> _renderSnapshotEnties;
		Profiler::TimeMeasurement *_renderFrameDuration = nullptr;

		void _registerSnapshotConsumer(
			const WindowIdentifier &identifier,
			spk::ThreadSafeSlot<spk::RenderSnapshot>::Consumer consumer,
			std::shared_ptr<std::atomic_bool> isRequested);
		void _createSurface(WindowSurface &surface, const std::weak_ptr<Window::Native> &native);
		void _destroySurface(WindowSurface &surface);
		void _render(WindowSurface &surface, const spk::RenderSnapshot &snapshot);
		void _consume(const SurfaceRegistrationRequest &request);
		void _consume(const SurfaceCreationRequest &request);
		void _consume(const SurfaceResizeRequest &request);
		void _consume(const SurfaceDeletionRequest &request);
		void _consumeRequests();
		[[nodiscard]] RenderSnapshotEntry *_tryGetSnapshotConsumer(const WindowIdentifier &identifier);

	protected:
		void consumeIncoming() override;
		void tickOnce(const WindowIdentifier &identifier, WindowSurface &surface) override;
		void release(WindowSurface &surface) override;

	public:
		RenderRuntime(
			Kernel::WakeEvent &wakeEvent,
			spk::ThreadSafeFIFO<RenderRequest>::Consumer renderRequestConsumer,
			spk::ThreadSafeFIFO<PlatformRequest>::Producer platformRequestProducer);
	};

	class Application::Impl
	{
	private:
		Kernel::WakeEvent _platformWakeEvent;
		std::unordered_map<WindowIdentifier, std::unique_ptr<Window>> _windows;
		struct WindowClosureOperation
		{
			Task<void> task;
			std::shared_ptr<Task<void>> stateDeletion = std::make_shared<Task<void>>();
			std::shared_ptr<Task<void>> surfaceDeletion = std::make_shared<Task<void>>();
			std::shared_ptr<Task<void>> nativeDeletion = std::make_shared<Task<void>>();
			std::optional<Task<void>::Answer::CompletionContract> surfaceContract;
			std::optional<Task<void>::Answer::CompletionContract> stateContract;
			std::optional<Task<void>::Answer::CompletionContract> nativeContract;
		};

		std::unordered_map<WindowIdentifier, std::unique_ptr<WindowClosureOperation>> _windowClosureOperations;
		std::vector<WindowIdentifier> _completedWindowClosures;
		std::mutex _windowClosureMutex;
		PlatformRequestProducer _platformRequestProducer;
		spk::ThreadSafeFIFO<EventRecord>::Producer _eventRecordProducer;
		spk::ThreadSafeFIFO<UpdateRequest>::Producer _updateRequestProducer;
		spk::ThreadSafeFIFO<RenderRequest>::Producer _renderRequestProducer;
		PlatformRuntime _platform;
		UpdateRuntime _updater;
		RenderRuntime _renderer;
		std::stop_source _stopSource;
		std::atomic<std::optional<int>> _exitCode{std::nullopt};
		std::mutex _workerExceptionMutex;
		std::exception_ptr _workerException = nullptr;

		explicit Impl(Channels channels);

		template <typename TRuntime>
		void _shutdownWorker(TRuntime &runtime);

		template <typename TRuntime>
		void _runWorker(TRuntime &runtime, std::stop_token stopToken);

		template <typename TRuntime>
		[[nodiscard]] std::jthread _startWorker(TRuntime &runtime);

		void _reportWorkerFailure(std::exception_ptr exception);
		void _rethrowWorkerFailure();
		void _stopAndJoinWorkers(std::jthread &updaterThread, std::jthread &rendererThread);
		void _registerWindowObjects(const WindowIdentifier &identifier, const Window::Configuration &configuration, std::shared_ptr<Window::Native> native, std::shared_ptr<Window::State> state, std::shared_ptr<WindowSurface> surface, spk::ThreadSafeSlot<spk::RenderSnapshot>::Endpoints channel, std::shared_ptr<std::atomic_bool> isRenderSnapshotRequested);
		[[nodiscard]] Task<void>::Answer _requestWindowClosure(const WindowIdentifier &identifier);
		void _requestAllWindowClosures();
		void _completeWindowClosure(const WindowIdentifier &identifier);
		void _removeCompletedWindows();
		void _finishExecution();
		void _processApplicationState(bool &closureRequested);
		void _runPlatform();
		void _shutdownAfterFailure() noexcept;

	public:
		Impl();
		[[nodiscard]] Window &window(const WindowIdentifier &identifier);
		[[nodiscard]] const Window &window(const WindowIdentifier &identifier) const;
		Window &createWindow(const WindowIdentifier &identifier, const Window::Configuration &configuration);
		[[nodiscard]] Task<void>::Answer closeWindow(const WindowIdentifier &identifier);
		void quit(int exitCode);
		int run();
	};
}
