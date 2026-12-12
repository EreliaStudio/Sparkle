#include <gtest/gtest.h>

#include <GL/glew.h>
#include <Windows.h>
#include <stb_image_write.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "core/application.hpp"
#include "core/context/render_context.hpp"
#include "core/context/update_context.hpp"
#include "diagnostics/logger.hpp"
#include "exception.hpp"
#include "input/device_context.hpp"
#include "input/macro.hpp"
#include "rendering/render_command.hpp"
#include "rendering/render_snapshot.hpp"
#include "sparkle_test.hpp"
#include "sparkle_test/image_comparison.hpp"
#include "ui/widget.hpp"
#include "ui/widget/push_button.hpp"
#include "ui/widget/tab_widget.hpp"
#include "ui/widget/text_area.hpp"
#include "ui/widget/text_edit.hpp"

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

	class MacroTestWidget final : public spk::Widget
	{
	private:
		spk::TextArea _status;
		std::size_t _keyPressCount = 0;
		std::size_t _keyReleaseCount = 0;
		spk::Font::Text _text;
		bool _heldObserved = false;
		bool _terminalReceived = false;
		const std::atomic_bool &_macroFinished;
		std::function<void()> _capture;

		void _refreshStatus()
		{
			auto text = spk::Font::textFromUTF8("Input probe | presses: " + std::to_string(_keyPressCount) + " | releases: " + std::to_string(_keyReleaseCount) + "\nText: ");
			text += _text.empty() ? U"(empty)" : _text;
			text += _heldObserved ? U"\nHeld Z observed: yes" : U"\nHeld Z observed: no";
			_status.setText(std::move(text));
		}

	protected:
		void _onGeometryChange() override
		{
			_status.setGeometry({.anchor = {0, 0}, .size = geometry().size});
		}

		void _onMouseButtonPressedEvent(spk::MouseButtonPressedEvent &event) override
		{
			if (event.record.button == spk::Mouse::Left && viewRegion().viewport.contains(event.device.position))
			{
				event.takeFocus(spk::FocusMode::Channel::Keyboard, this);
				event.consumed = true;
			}
		}

		void _onPassiveKeyPressedEvent(spk::KeyPressedEvent &event) override
		{
			if (event.record.key == spk::Keyboard::F24)
			{
				_terminalReceived = true;
			}
		}

		void _onKeyPressedEvent(spk::KeyPressedEvent &event) override
		{
			if (event.record.key != spk::Keyboard::F24)
			{
				++_keyPressCount;
				_refreshStatus();
				event.consumed = true;
			}
		}

		void _onKeyReleasedEvent(spk::KeyReleasedEvent &event) override
		{
			if (event.record.key != spk::Keyboard::F24)
			{
				++_keyReleaseCount;
				_refreshStatus();
				event.consumed = true;
			}
		}

		void _onTextInputEvent(spk::TextInputEvent &event) override
		{
			_text.push_back(event.record.glyph);
			_refreshStatus();
			event.consumed = true;
		}

		void _updateState(spk::UpdateContext &, spk::DeviceContext &devices) override
		{
			if (!_heldObserved && devices.keyboard[spk::Keyboard::Z] == spk::InputState::Down)
			{
				_heldObserved = true;
				_refreshStatus();
			}
		}

		void _buildRenderSnapshot(spk::RenderSnapshot::Builder &builder) override
		{
			if (_terminalReceived && _macroFinished.load())
			{
				builder.renderPass({"macro.capture", std::numeric_limits<spk::RenderPass::Order>::max()}).emplace<CallbackRenderCommand>(_capture);
			}
		}

	public:
		MacroTestWidget(std::string name, spk::Widget *parent, const std::atomic_bool &macroFinished, std::function<void()> capture) :
			Widget(std::move(name), parent),
			_status("status", this),
			_macroFinished(macroFinished),
			_capture(std::move(capture))
		{
			_status.setTextSize({18, 1});
			_refreshStatus();
			activate();
		}

		[[nodiscard]] std::size_t keyPressCount() const noexcept
		{
			return _keyPressCount;
		}
		[[nodiscard]] std::size_t keyReleaseCount() const noexcept
		{
			return _keyReleaseCount;
		}
		[[nodiscard]] const spk::Font::Text &text() const noexcept
		{
			return _text;
		}
		[[nodiscard]] bool heldKeyObserved() const noexcept
		{
			return _heldObserved;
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

	void macroApplicationGolden(bool withKeyboard)
	{
		const std::string scenario = withKeyboard ? "keyboard_text_wait" : "mouse_pages";
		const auto actual = sparkle_test::resultImagePath("input/macros", scenario);
		const auto expected = sparkle_test::expectedImagePath("input/macros", scenario);
		const auto difference = sparkle_test::resultImagePath("input/macros", scenario + "_difference");
		spk::Application application;
		auto configuration = offscreenConfiguration("Sparkle macro golden");
		configuration.area.size = {640, 480};
		auto &window = application.createWindow("macro-golden", configuration);
		std::atomic_bool macroFinished = false;
		std::atomic_bool captured = false;
		spk::TabWidget pages("pages", &window.root());
		spk::Widget actions("actions", &pages);
		spk::Widget settings("settings", &pages);
		spk::Widget review("review", &pages);
		pages.addPage("Actions", &actions);
		pages.addPage("Settings", &settings);
		pages.addPage("Review", &review);
		pages.setTabWidth(190);
		pages.setGeometry({.anchor = {20, 20}, .size = {600, 260}});
		spk::PushButton increment("increment", &actions);
		increment.setText("Increment");
		increment.setGeometry({.anchor = {20, 20}, .size = {180, 48}});
		spk::PushButton toggle("toggle", &actions);
		toggle.setText("Enable option");
		toggle.setGeometry({.anchor = {220, 20}, .size = {180, 48}});
		spk::TextArea instructions("instructions", &actions);
		instructions.setText("Macro-driven application\nUse the buttons, edit a setting, then review the result.");
		instructions.setGeometry({.anchor = {20, 90}, .size = {540, 100}});
		spk::TextEdit edit("setting", &settings);
		edit.setPlaceholder("Enter a setting");
		edit.setGeometry({.anchor = {20, 20}, .size = {400, 48}});
		spk::TextArea summary("summary", &review);
		summary.setTextSize({20, 1});
		summary.setGeometry({.anchor = {20, 20}, .size = {540, 180}});
		int clicks = 0;
		bool enabled = false;
		const auto refresh = [&] {
			auto text = spk::Font::textFromUTF8("Review\nActions: " + std::to_string(clicks) + "\nOption: " + (enabled ? "enabled" : "disabled") + "\nSetting: ");
			text += edit.text().empty() ? U"(empty)" : edit.text();
			summary.setText(std::move(text));
		};
		auto incrementContract = increment.subscribeToClick([&] {
			++clicks;
			refresh();
		});
		auto toggleContract = toggle.subscribeToClick([&] {
			enabled = !enabled;
			toggle.setText(enabled ? "Disable option" : "Enable option");
			refresh();
		});
		auto editContract = edit.subscribeToEdition([&](const auto &) {
			refresh();
		});
		refresh();
		MacroTestWidget probe("input-probe", &window.root(), macroFinished, [&] {
			if (captured.load())
			{
				return;
			}
			GLint framebuffer = 0;
			GLint readBuffer = 0;
			GLint alignment = 0;
			::glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &framebuffer);
			::glGetIntegerv(GL_READ_BUFFER, &readBuffer);
			::glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
			if (framebuffer != 0)
			{
				throw std::runtime_error("Macro golden capture must read the real window framebuffer");
			}
			std::vector<std::uint8_t> pixels(640 * 480 * 4);
			::glReadBuffer(GL_BACK);
			::glPixelStorei(GL_PACK_ALIGNMENT, 1);
			::glReadPixels(0, 0, 640, 480, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
			::glPixelStorei(GL_PACK_ALIGNMENT, alignment);
			::glReadBuffer(static_cast<GLenum>(readBuffer));
			if (::glGetError() != GL_NO_ERROR)
			{
				throw std::runtime_error("Macro golden framebuffer capture failed");
			}
			constexpr std::size_t rowSize = 640 * 4;
			for (std::size_t y = 0; y < 480 / 2; ++y)
			{
				auto top = pixels.begin() + static_cast<std::ptrdiff_t>(y * rowSize);
				auto bottom = pixels.begin() + static_cast<std::ptrdiff_t>((479 - y) * rowSize);
				std::swap_ranges(top, top + static_cast<std::ptrdiff_t>(rowSize), bottom);
			}
			std::filesystem::create_directories(actual.parent_path());
			if (!::stbi_write_png(actual.string().c_str(), 640, 480, 4, pixels.data(), 640 * 4))
			{
				throw std::runtime_error("Could not save macro golden capture");
			}
			captured.store(true);
			application.quit();
		});
		probe.setGeometry({.anchor = {40, 310}, .size = {560, 140}});
		ApplicationProbeWidget ready("ready", &window.root());
		std::exception_ptr failure;
		std::jthread playback([&] {
			const auto startupDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
			while (ready.renderCalls.load() == 0 && std::chrono::steady_clock::now() < startupDeadline)
			{
				std::this_thread::yield();
			}
			if (ready.renderCalls.load() == 0)
			{
				ADD_FAILURE() << "Timed out waiting for the macro application to render its first frame";
				application.quit(EXIT_FAILURE);
				return;
			}
			try
			{
				spk::Macro::Builder builder;
				const auto click = [&](int x, int y) {
					builder.add("/mouseMove " + std::to_string(x) + " " + std::to_string(y));
					builder.add("/mousePress Left");
					builder.add("/mouseRelease Left");
				};
				click(100, 100);
				click(100, 100);
				click(300, 100);
				click(280, 40);
				if (withKeyboard)
				{
					click(100, 100);
					for (const auto &glyph : {"U+0048", "U+0069", "U+0020", "U+00E9"})
					{
						builder.add("/textInput " + std::string(glyph));
					}
					click(100, 330);
					builder.add("/keyPress A");
					builder.add("/keyRelease A");
					for (const auto &glyph : {"U+0041", "U+0020", "U+00E9"})
					{
						builder.add("/textInput " + std::string(glyph));
					}
					builder.add("/keyPress Z");
					builder.add("/wait 100");
					builder.add("/keyRelease Z");
				}
				click(490, 40);
				builder.add("/keyPress F24");
				spk::Macro::Executor executor;
				executor.execute(builder.build(), window);
				macroFinished.store(true);
			} catch (...)
			{
				failure = std::current_exception();
				spk::logException(failure, "Golden macro playback failed");
				application.quit(EXIT_FAILURE);
				return;
			}
			const auto captureDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
			while (!captured.load() && std::chrono::steady_clock::now() < captureDeadline)
			{
				std::this_thread::yield();
			}
			if (!captured.load())
			{
				ADD_FAILURE() << "Timed out waiting for the frame after macro completion and terminal event consumption";
				application.quit(EXIT_FAILURE);
			}
		});

		EXPECT_EQ(application.run(), EXIT_SUCCESS);
		playback.join();
		ASSERT_EQ(failure, nullptr);
		ASSERT_TRUE(captured.load());
		EXPECT_EQ(clicks, 2);
		EXPECT_TRUE(enabled);
		EXPECT_EQ(pages.selectedIndex(), 2u);
		EXPECT_EQ(edit.text(), withKeyboard ? U"Hi \u00E9" : U"");
		EXPECT_EQ(probe.keyPressCount(), withKeyboard ? 2u : 0u);
		EXPECT_EQ(probe.keyReleaseCount(), withKeyboard ? 2u : 0u);
		EXPECT_EQ(probe.text(), withKeyboard ? U"A \u00E9" : U"");
		EXPECT_EQ(probe.heldKeyObserved(), withKeyboard);
		ASSERT_TRUE(std::filesystem::exists(expected)) << "Missing golden reference: " << expected << "\nCandidate image: " << actual;
		const auto comparison = sparkle_test::compareImages(actual, expected, difference);
		EXPECT_TRUE(comparison.matches) << "Actual: " << actual << "\nExpected: " << expected << "\nDifference: " << difference;
	}
}

TEST(MacroApplicationGolden, MouseClicksNavigatePagesAndChangeSettings)
{
	macroApplicationGolden(false);
}

TEST(MacroApplicationGolden, KeyboardTextAndHeldInputReachTheRenderedApplication)
{
	macroApplicationGolden(true);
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
		std::atomic_bool applicationDestroyed = false;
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
						const auto destructionDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
						while (!applicationDestroyed.load() && std::chrono::steady_clock::now() < destructionDeadline)
						{
							std::this_thread::yield();
						}
						if (!applicationDestroyed.load())
						{
							throw std::runtime_error("Application destruction did not complete during the active invocation");
						}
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
		applicationDestroyed.store(true);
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
