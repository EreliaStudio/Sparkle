#include <gtest/gtest.h>

#ifdef _WIN32
#	include <Windows.h>
#endif

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>

#include "application/application.hpp"
#include "application/widget.hpp"
#include "core/base/exception.hpp"
#include "core/runtime/logger.hpp"
#include "core/runtime/update_context.hpp"
#include "gpu/rendering/render_command.hpp"
#include "gpu/rendering/render_context.hpp"
#include "gpu/rendering/render_snapshot.hpp"
#include "sparkle_test.hpp"

// Xlib defines a Status macro that collides with spk::Task<T>::Status.
#if defined(__linux__)
#	include <X11/Xlib.h>
#	include <X11/Xutil.h>
#	include <X11/keysym.h>
#	undef Status
#endif

static_assert(!std::is_copy_constructible_v<spk::Application>);
static_assert(!std::is_copy_assignable_v<spk::Application>);
static_assert(!std::is_move_constructible_v<spk::Application>);
static_assert(!std::is_move_assignable_v<spk::Application>);

namespace
{
	class CallbackRenderCommand final : public spk::RenderCommand
	{
	private:
		std::function<void()> _callback;

	public:
		explicit CallbackRenderCommand(std::function<void()> callback) :
			_callback(std::move(callback))
		{
		}

		void execute(spk::RenderContext &) const override
		{
			_callback();
		}
	};

	class ApplicationProbeWidget : public spk::Widget
	{
	private:
		std::function<void()> _onRender;

	protected:
		void _updateState(spk::UpdateContext &) override
		{
			++updateCalls;
		}

		void _buildRenderSnapshot(spk::RenderSnapshot::Builder &builder) override
		{
			++snapshotCalls;
			builder.renderPass(targetRenderPass()).emplace<CallbackRenderCommand>([this] {
				++renderCalls;
				if (_onRender)
				{
					_onRender();
				}
			});
		}

		void _onKeyPressedEvent(spk::KeyPressedEvent &event) override
		{
			if (event.record.key == spk::Keyboard::F1 || event.record.key == spk::Keyboard::F24)
			{
				++keyCalls;
			}
		}

		void _onMouseButtonPressedEvent(spk::MouseButtonPressedEvent &event) override
		{
			if (event.record.button == spk::Mouse::Button::Left)
			{
				++mouseCalls;
			}
		}

	public:
		std::atomic_size_t updateCalls = 0;
		std::atomic_size_t snapshotCalls = 0;
		std::atomic_size_t renderCalls = 0;
		std::atomic_size_t keyCalls = 0;
		std::atomic_size_t mouseCalls = 0;

		ApplicationProbeWidget(std::string name, spk::Widget *parent, std::function<void()> onRender = {}) :
			spk::Widget(std::move(name), parent),
			_onRender(std::move(onRender))
		{
			if (parent != nullptr)
			{
				setGeometry(parent->geometry());
			}
			activate();
		}
	};

	class ThrowingUpdateWidget final : public spk::Widget
	{
	protected:
		void _updateState(spk::UpdateContext &) override
		{
			throw std::runtime_error("injected update failure");
		}

	public:
		ThrowingUpdateWidget(std::string name, spk::Widget *parent) :
			spk::Widget(std::move(name), parent)
		{
			activate();
		}
	};

	[[nodiscard]] spk::Window::Configuration offscreenConfiguration(const char *title)
	{
		return spk::Window::Configuration{
			.title = title,
			.area = spk::Rect2D{
				.anchor = {-32000, -32000},
				.size = {32, 32}},
			.backgroundColor = spk::Color{0.05f, 0.05f, 0.08f, 1.0f}};
	}

	bool nativeInputAvailable()
	{
#if defined(_WIN32)
		return true;
#elif defined(__linux__)
		return std::getenv("DISPLAY") != nullptr;
#else
		return false;
#endif
	}

#if defined(__linux__)
	::Window findX11Window(Display *display, ::Window window, const char *title)
	{
		char *name = nullptr;
		if (::XFetchName(display, window, &name) != 0 && name != nullptr)
		{
			const bool matches = std::string(name) == title;
			::XFree(name);
			if (matches)
			{
				return window;
			}
		}

		::Window root = 0;
		::Window parent = 0;
		::Window *children = nullptr;
		unsigned int childCount = 0;
		if (::XQueryTree(display, window, &root, &parent, &children, &childCount) == 0)
		{
			return 0;
		}

		::Window found = 0;
		for (unsigned int index = 0; index < childCount && found == 0; ++index)
		{
			found = findX11Window(display, children[index], title);
		}
		if (children != nullptr)
		{
			::XFree(children);
		}
		return found;
	}
#endif

	bool postNativeF1Key(const char *title)
	{
#if defined(_WIN32)
		HWND handle = ::FindWindowA(nullptr, title);
		return handle != nullptr && ::PostMessageW(handle, WM_KEYDOWN, VK_F1, 0) != FALSE;
#elif defined(__linux__)
		Display *display = ::XOpenDisplay(nullptr);
		if (display == nullptr)
		{
			return false;
		}
		const ::Window handle = findX11Window(display, DefaultRootWindow(display), title);
		const KeyCode keycode = ::XKeysymToKeycode(display, XK_F1);
		bool sent = false;
		if (handle != 0 && keycode != 0)
		{
			XEvent event{};
			event.xkey.type = KeyPress;
			event.xkey.display = display;
			event.xkey.window = handle;
			event.xkey.root = DefaultRootWindow(display);
			event.xkey.subwindow = None;
			event.xkey.time = CurrentTime;
			event.xkey.x = 1;
			event.xkey.y = 1;
			event.xkey.x_root = 1;
			event.xkey.y_root = 1;
			event.xkey.same_screen = True;
			event.xkey.keycode = keycode;
			event.xkey.state = 0;
			sent = ::XSendEvent(display, handle, False, KeyPressMask, &event) != 0;
			::XSync(display, False);
		}
		::XCloseDisplay(display);
		return sent;
#else
		(void)title;
		return false;
#endif
	}
}

TEST(ApplicationTest, EmptyApplicationCanQuitBeforeRunWithRequestedExitCode)
{
	spk::Application application;
	application.quit(23);

	EXPECT_EQ(application.run(), 23);
}

TEST(ApplicationTest, WindowLookupProvidesMutableAndConstAccess)
{
	spk::Application application;
	spk::Window &created = application.createWindow("lookup", offscreenConfiguration("lookup"));

	EXPECT_EQ(&application.window("lookup"), &created);
	const spk::Application &constApplication = application;
	EXPECT_EQ(&constApplication.window("lookup"), &created);

	static_cast<void>(application.closeWindow("lookup"));
	application.quit();
	EXPECT_EQ(application.run(), EXIT_SUCCESS);
}

TEST(ApplicationTest, CreatedWindowRootUsesConfiguredClientSizeBeforeRun)
{
	spk::Application application;
	spk::Window::Configuration configuration = offscreenConfiguration("initial geometry");
	configuration.area.size = {320, 240};

	spk::Window &window = application.createWindow("initial-geometry", configuration);

	EXPECT_EQ(
		window.root().geometry(),
		(spk::Rect2D{
			.anchor = {0, 0},
			.size = {320, 240}}));

	static_cast<void>(application.closeWindow("initial-geometry"));
	application.quit();
	EXPECT_EQ(application.run(), EXIT_SUCCESS);
}

TEST(ApplicationTest, ChildCreatedBeforeRunUsesInitializedRootGeometry)
{
	spk::Application application;
	spk::Window::Configuration configuration = offscreenConfiguration("initialized child");
	configuration.area.size = {320, 240};

	spk::Window &window = application.createWindow("initialized-child", configuration);
	ApplicationProbeWidget child("child", &window.root());
	child.setGeometry(window.root().geometry());

	EXPECT_EQ(child.geometry().size, spk::Vector2UInt(320, 240));
	EXPECT_EQ(child.viewRegion().viewport.size, spk::Vector2UInt(320, 240));

	static_cast<void>(application.closeWindow("initialized-child"));
	application.quit();
	EXPECT_EQ(application.run(), EXIT_SUCCESS);
}

TEST(ApplicationTest, DuplicateWindowIdentifierThrowsLogicError)
{
	spk::Application application;
	application.createWindow("duplicate", offscreenConfiguration("first"));

	EXPECT_THROW(
		application.createWindow("duplicate", offscreenConfiguration("second")),
		std::logic_error);

	static_cast<void>(application.closeWindow("duplicate"));
	application.quit();
	EXPECT_EQ(application.run(), EXIT_SUCCESS);
}

TEST(ApplicationTest, UnknownWindowLookupAndCloseThrowOutOfRange)
{
	spk::Application application;

	EXPECT_THROW((void)application.window("missing"), std::out_of_range);
	const spk::Application &constApplication = application;
	EXPECT_THROW((void)constApplication.window("missing"), std::out_of_range);
	EXPECT_THROW(static_cast<void>(application.closeWindow("missing")), std::out_of_range);
}

TEST(ApplicationTest, MultiplePendingWindowsCanBeClosedAndAllRuntimesJoin)
{
	spk::Application application;
	application.createWindow("first", offscreenConfiguration("first"));
	application.createWindow("second", offscreenConfiguration("second"));

	static_cast<void>(application.closeWindow("first"));
	static_cast<void>(application.closeWindow("second"));
	application.quit(7);

	EXPECT_EQ(application.run(), 7);
	EXPECT_THROW((void)application.window("first"), std::out_of_range);
	EXPECT_THROW((void)application.window("second"), std::out_of_range);
}

TEST(ApplicationTest, QuitBeforeRunningClosesCreatedWindowsAndPreservesExitCode)
{
	spk::Application application;
	application.createWindow("quit-before-run", offscreenConfiguration("quit-before-run"));
	application.quit(31);

	EXPECT_EQ(application.run(), 31);
	EXPECT_THROW((void)application.window("quit-before-run"), std::out_of_range);
}

TEST(ApplicationTest, StandardReadyWindowInitializationUpdateRenderAndClose)
{
	spk::Application application;
	spk::Window &window = application.createWindow("standard-runtime", offscreenConfiguration("standard-runtime"));
	std::atomic_bool closureRequested = false;
	std::optional<spk::Task<void>::Answer> closureAnswer;
	ApplicationProbeWidget probe("probe", &window.root(), [&] {
		if (!closureRequested.exchange(true))
		{
			closureAnswer.emplace(application.closeWindow("standard-runtime"));
			EXPECT_EQ(closureAnswer->status(), spk::Task<void>::Status::Pending);
		}
	});

	EXPECT_EQ(application.run(), EXIT_SUCCESS);
	ASSERT_TRUE(closureAnswer.has_value());
	EXPECT_EQ(closureAnswer->status(), spk::Task<void>::Status::Completed);
	EXPECT_GT(probe.updateCalls.load(), 0u);
	EXPECT_GT(probe.snapshotCalls.load(), 0u);
	EXPECT_GT(probe.renderCalls.load(), 0u);
	EXPECT_THROW((void)application.window("standard-runtime"), std::out_of_range);
}

TEST(ApplicationTest, RepeatedCloseRequestsAreIdempotentlyCoordinated)
{
	spk::Application application;
	spk::Window &window = application.createWindow("repeated-close", offscreenConfiguration("repeated-close"));
	std::atomic_bool closureRequested = false;
	ApplicationProbeWidget probe("probe", &window.root(), [&] {
		if (!closureRequested.exchange(true))
		{
			static_cast<void>(application.closeWindow("repeated-close"));
			static_cast<void>(application.closeWindow("repeated-close"));
		}
	});

	EXPECT_EQ(application.run(), EXIT_SUCCESS);
	EXPECT_TRUE(closureRequested.load());
	EXPECT_THROW((void)application.window("repeated-close"), std::out_of_range);
}

TEST(ApplicationTest, QuitWhileRunIsActiveStopsAndJoinsAllRuntimes)
{
	spk::Application application;
	spk::Window &window = application.createWindow("active-quit", offscreenConfiguration("active-quit"));
	std::atomic_bool quitRequested = false;
	ApplicationProbeWidget probe("probe", &window.root(), [&] {
		if (!quitRequested.exchange(true))
		{
			application.quit(19);
			static_cast<void>(application.closeWindow("active-quit"));
		}
	});

	EXPECT_EQ(application.run(), 19);
	EXPECT_TRUE(quitRequested.load());
}

TEST(ApplicationTest, InjectedAndNativeInputShareQueueAndRespectReceivingWindow)
{
	if (!nativeInputAvailable())
	{
		GTEST_SKIP() << "Native display is not available";
		return;
	}

	spk::Application application;
	constexpr const char *firstTitle = "Sparkle injection first";
	constexpr const char *secondTitle = "Sparkle injection second";
	spk::Window &firstWindow = application.createWindow("injection-first", offscreenConfiguration(firstTitle));
	spk::Window &secondWindow = application.createWindow("injection-second", offscreenConfiguration(secondTitle));
	ApplicationProbeWidget first("first", &firstWindow.root());
	ApplicationProbeWidget second("second", &secondWindow.root());

	spk::KeyPressedRecord syntheticKey{};
	syntheticKey.windowIdentifier = "injection-second";
	syntheticKey.key = spk::Keyboard::F1;
	firstWindow.insertEventRecord(syntheticKey);
	spk::MouseButtonPressedRecord syntheticMouse{};
	syntheticMouse.windowIdentifier = "injection-first";
	syntheticMouse.button = spk::Mouse::Button::Left;
	secondWindow.insertEventRecord(syntheticMouse);

	std::atomic_bool helperSucceeded = false;
	std::jthread helper([&] {
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (std::chrono::steady_clock::now() < deadline && (first.keyCalls.load() < 1 || second.mouseCalls.load() < 1))
		{
			std::this_thread::yield();
		}
		if (first.keyCalls.load() != 1 || second.mouseCalls.load() != 1 || first.mouseCalls.load() != 0 || second.keyCalls.load() != 0)
		{
			application.quit(EXIT_FAILURE);
			return;
		}

		bool nativeKeyPosted = false;
		while (std::chrono::steady_clock::now() < deadline && !nativeKeyPosted)
		{
			nativeKeyPosted = postNativeF1Key(firstTitle);
			if (!nativeKeyPosted)
			{
				std::this_thread::yield();
			}
		}
		while (std::chrono::steady_clock::now() < deadline && first.keyCalls.load() < 2)
		{
			std::this_thread::yield();
		}

		const bool succeeded =
			nativeKeyPosted &&
			first.keyCalls.load() == 2 &&
			first.mouseCalls.load() == 0 &&
			second.keyCalls.load() == 0 &&
			second.mouseCalls.load() == 1;
		helperSucceeded.store(succeeded);
		application.quit(succeeded ? EXIT_SUCCESS : EXIT_FAILURE);
	});

	EXPECT_EQ(application.run(), EXIT_SUCCESS);
	helper.join();
	EXPECT_TRUE(helperSucceeded.load());
	EXPECT_EQ(first.keyCalls.load(), 2u);
	EXPECT_EQ(first.mouseCalls.load(), 0u);
	EXPECT_EQ(second.keyCalls.load(), 0u);
	EXPECT_EQ(second.mouseCalls.load(), 1u);
}

#ifdef _WIN32
TEST(ApplicationTest, EventRoutingTargetsOnlyTheMatchingWindow)
{
	spk::Application application;
	spk::Window &firstWindow = application.createWindow("routing-first", offscreenConfiguration("Sparkle routing first"));
	spk::Window &secondWindow = application.createWindow("routing-second", offscreenConfiguration("Sparkle routing second"));
	ApplicationProbeWidget first("first", &firstWindow.root());
	ApplicationProbeWidget second("second", &secondWindow.root());
	std::atomic_bool helperSucceeded = false;
	std::jthread helper([&] {
		HWND firstHandle = nullptr;
		HWND secondHandle = nullptr;
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (std::chrono::steady_clock::now() < deadline && (firstHandle == nullptr || secondHandle == nullptr))
		{
			firstHandle = ::FindWindowA(nullptr, "Sparkle routing first");
			secondHandle = ::FindWindowA(nullptr, "Sparkle routing second");
			std::this_thread::yield();
		}
		if (firstHandle == nullptr || secondHandle == nullptr)
		{
			application.quit(EXIT_FAILURE);
			return;
		}
		::PostMessageW(firstHandle, WM_KEYDOWN, VK_F24, 0);
		while (std::chrono::steady_clock::now() < deadline && first.keyCalls.load() == 0)
		{
			std::this_thread::yield();
		}
		helperSucceeded.store(first.keyCalls.load() != 0 && second.keyCalls.load() == 0);
		::PostMessageW(firstHandle, WM_CLOSE, 0, 0);
		::PostMessageW(secondHandle, WM_CLOSE, 0, 0);
	});

	EXPECT_EQ(application.run(), EXIT_SUCCESS);
	helper.join();
	EXPECT_TRUE(helperSucceeded.load());
	EXPECT_EQ(second.keyCalls.load(), 0u);
}

#endif

TEST(ApplicationTest, WorkerExceptionsAreLoggedBeforeCrossingTheRunBoundary)
{
	const auto path = sparkle_test::freshResultFilePath("application", "worker_failure.log");
	auto output = spk::logger.addOutput(path, spk::Logger::Level::Error);
	spk::Application application;
	spk::Window &window = application.createWindow("worker-failure", offscreenConfiguration("worker-failure"));
	ThrowingUpdateWidget throwing("throwing", &window.root());

	EXPECT_THROW((void)application.run(), spk::Exception);
	EXPECT_THROW((void)application.window("worker-failure"), std::out_of_range);

	const std::string log = sparkle_test::readTextFile(path);
	EXPECT_NE(log.find("[Error]"), std::string::npos);
	EXPECT_NE(log.find("update runtime"), std::string::npos);
	EXPECT_NE(log.find("worker-failure"), std::string::npos);
	EXPECT_NE(log.find("injected update failure"), std::string::npos);
}

TEST(ApplicationTest, RuntimeFailuresReceiveApplicationContext)
{
	spk::Application application;
	spk::Window &window = application.createWindow("context-failure", offscreenConfiguration("context-failure"));
	ThrowingUpdateWidget throwing("throwing", &window.root());

	try
	{
		(void)application.run();
		FAIL() << "Expected worker failure";
	} catch (const spk::Exception &exception)
	{
		const std::string message = exception.what();
		EXPECT_NE(message.find("update runtime"), std::string::npos);
		EXPECT_NE(message.find("context-failure"), std::string::npos);
		EXPECT_NE(message.find("injected update failure"), std::string::npos);
	}
}
