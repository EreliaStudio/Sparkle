#include <gtest/gtest.h>

#include <Windows.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>

#include "core/application.hpp"
#include "core/context/render_context.hpp"
#include "core/context/update_context.hpp"
#include "diagnostics/logger.hpp"
#include "exception.hpp"
#include "input/macro.hpp"
#include "rendering/render_command.hpp"
#include "rendering/render_snapshot.hpp"
#include "sparkle_test.hpp"
#include "ui/widget.hpp"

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
			if (event.record.key == spk::Keyboard::F24)
			{
				++keyCalls;
			}
		}

	public:
		std::atomic_size_t updateCalls = 0;
		std::atomic_size_t snapshotCalls = 0;
		std::atomic_size_t renderCalls = 0;
		std::atomic_size_t keyCalls = 0;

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

TEST(ApplicationTest, InjectedAndNativeEventsUseTheSameQueueAndRespectTheReceivingWindow)
{
	spk::Application application;
	spk::Window &firstWindow = application.createWindow("injection-first", offscreenConfiguration("Sparkle injection first"));
	spk::Window &secondWindow = application.createWindow("injection-second", offscreenConfiguration("Sparkle injection second"));
	ApplicationProbeWidget first("first", &firstWindow.root());
	ApplicationProbeWidget second("second", &secondWindow.root());
	spk::KeyPressedRecord record{};
	record.windowIdentifier = "injection-second";
	record.key = spk::Keyboard::F24;
	firstWindow.insertEventRecord(record);
	std::atomic_bool helperSucceeded = false;
	std::jthread helper([&] {
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		HWND handle = nullptr;
		while (std::chrono::steady_clock::now() < deadline && (handle == nullptr || first.keyCalls.load() == 0))
		{
			handle = ::FindWindowA(nullptr, "Sparkle injection first");
			std::this_thread::yield();
		}
		if (handle == nullptr || first.keyCalls.load() != 1)
		{
			application.quit(EXIT_FAILURE);
			return;
		}
		::PostMessageW(handle, WM_KEYDOWN, VK_F24, 0);
		while (std::chrono::steady_clock::now() < deadline && first.keyCalls.load() < 2)
		{
			std::this_thread::yield();
		}
		helperSucceeded.store(first.keyCalls.load() == 2 && second.keyCalls.load() == 0);
		application.quit(helperSucceeded.load() ? EXIT_SUCCESS : EXIT_FAILURE);
	});

	EXPECT_EQ(application.run(), EXIT_SUCCESS);
	helper.join();
	EXPECT_TRUE(helperSucceeded.load());
	EXPECT_EQ(first.keyCalls.load(), 2u);
	EXPECT_EQ(second.keyCalls.load(), 0u);
}

TEST(ApplicationTest, MacroWaitLeavesUpdatesAndNativeInputRunning)
{
	spk::Application application;
	auto &window = application.createWindow("macro-wait", offscreenConfiguration("Sparkle macro wait"));
	ApplicationProbeWidget probe("probe", &window.root());
	bool updatesContinued = false;
	std::exception_ptr failure;
	std::jthread playback([&] {
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (probe.renderCalls.load() == 0 && std::chrono::steady_clock::now() < deadline)
		{
			std::this_thread::yield();
		}
		if (probe.renderCalls.load() == 0)
		{
			application.quit(EXIT_FAILURE);
			return;
		}
		try
		{
			spk::Macro::Executor executor;
			std::size_t before = 0;
			executor.commandParser().addCommand({
				.name = "before",
				.description = "Observe update progress",
				.parameters = {},
				.callback = [&](const auto &) {
					before = probe.updateCalls.load();
					const auto handle = ::FindWindowA(nullptr, "Sparkle macro wait");
					if (handle == nullptr || !::PostMessageW(handle, WM_KEYDOWN, VK_F24, 0))
					{
						throw std::runtime_error("Could not post native input during macro playback");
					}
				},
			});
			executor.commandParser().addCommand({
				.name = "after",
				.description = "Observe update progress",
				.parameters = {},
				.callback = [&](const auto &) {
					updatesContinued = probe.updateCalls.load() > before;
				},
			});
			spk::Macro::Builder builder;
			builder.add("/before");
			builder.add("/keyPress F24");
			builder.add("/wait 100");
			builder.add("/keyRelease F24");
			builder.add("/after");
			executor.execute(builder.build(), window);
		} catch (...)
		{
			failure = std::current_exception();
		}
		application.quit(failure == nullptr && updatesContinued ? EXIT_SUCCESS : EXIT_FAILURE);
	});

	EXPECT_EQ(application.run(), EXIT_SUCCESS);
	playback.join();
	EXPECT_EQ(failure, nullptr);
	EXPECT_TRUE(updatesContinued);
	EXPECT_EQ(probe.keyCalls.load(), 2u);
}

TEST(ApplicationTest, MacroFinishesItsWaitAndReportsClosureAfterApplicationDestruction)
{
	for (const bool appendCommand : {false, true})
	{
		SCOPED_TRACE(appendCommand);
		auto application = std::make_unique<spk::Application>();
		auto &window = application->createWindow("macro-close", offscreenConfiguration("Sparkle macro closure"));
		const auto retained = window;
		std::atomic_bool waitEntered = false;
		std::atomic_bool waitFinished = false;
		std::atomic_bool closureRequested = false;
		std::atomic_bool closureDuringWait = false;
		ApplicationProbeWidget probe("probe", &window.root(), [&] {
			if (waitEntered.load() && !closureRequested.exchange(true))
			{
				closureDuringWait.store(!waitFinished.load());
				application->quit(19);
			}
		});
		bool reportedClosure = false;
		bool commandAfterWait = false;
		std::chrono::steady_clock::duration waited{};
		std::string diagnostic;
		std::exception_ptr unexpected;
		std::jthread playback([&] {
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
			while (probe.renderCalls.load() == 0 && std::chrono::steady_clock::now() < deadline)
			{
				std::this_thread::yield();
			}
			if (probe.renderCalls.load() == 0)
			{
				application->quit(EXIT_FAILURE);
				return;
			}
			try
			{
				spk::Macro::Executor executor;
				executor.commandParser().addCommand({
					.name = "waitForClosure",
					.description = "Expose the active invocation, then run the real wait command",
					.parameters = {},
					.callback = [&](const auto &) {
						const auto begin = std::chrono::steady_clock::now();
						waitEntered.store(true);
						const auto result = executor.commandParser().execute("/wait 200");
						EXPECT_EQ(result.status, spk::CommandParser::Status::Accepted);
						waited = std::chrono::steady_clock::now() - begin;
						waitFinished.store(true);
					},
				});
				executor.commandParser().addCommand({
					.name = "after",
					.description = "Must not execute",
					.parameters = {},
					.callback = [&](const auto &) {
						commandAfterWait = true;
					},
				});
				spk::Macro::Builder builder;
				builder.add("/waitForClosure");
				if (appendCommand)
				{
					builder.add("/after");
				}
				try
				{
					executor.execute(builder.build(), window);
				} catch (const spk::Exception &error)
				{
					reportedClosure = true;
					diagnostic = error.what();
				}
			} catch (...)
			{
				unexpected = std::current_exception();
				if (!waitEntered.load())
				{
					application->quit(EXIT_FAILURE);
				}
			}
		});

		EXPECT_EQ(application->run(), 19);
		application.reset();
		playback.join();
		EXPECT_EQ(unexpected, nullptr);
		EXPECT_TRUE(retained.isClosed());
		EXPECT_TRUE(closureRequested.load());
		EXPECT_TRUE(closureDuringWait.load());
		EXPECT_TRUE(waitFinished.load());
		EXPECT_GE(waited, std::chrono::milliseconds(200));
		EXPECT_TRUE(reportedClosure);
		EXPECT_NE(diagnostic.find("closing or closed"), std::string::npos);
		EXPECT_FALSE(commandAfterWait);
	}
}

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
