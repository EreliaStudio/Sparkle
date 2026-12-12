#include "input/macro.hpp"

#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>

namespace
{
	template <typename TValue>
	[[nodiscard]] TValue number(std::string_view text)
	{
		TValue value{};
		const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
		if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
		{
			throw spk::Exception("Invalid numeric value [" + std::string(text) + "]");
		}
		if constexpr (std::is_floating_point_v<TValue>)
		{
			if (!std::isfinite(value))
			{
				throw spk::Exception("Expected a finite numeric value");
			}
		}
		return value;
	}

	[[nodiscard]] spk::Keyboard::Key key(const std::string &name)
	{
		const auto value = spk::fromString(name);
		if (!value.has_value())
		{
			throw spk::Exception("Unknown keyboard key [" + name + "]");
		}
		return *value;
	}

	[[nodiscard]] spk::Mouse::Button button(const std::string &name)
	{
		if (name == "Left")
		{
			return spk::Mouse::Left;
		}
		if (name == "Right")
		{
			return spk::Mouse::Right;
		}
		if (name == "Middle")
		{
			return spk::Mouse::Middle;
		}
		throw spk::Exception("Unknown mouse button [" + name + "]");
	}

	[[nodiscard]] char32_t glyph(std::string_view text)
	{
		std::uint32_t value{};
		if (!text.starts_with("U+"))
		{
			throw spk::Exception("Expected a Unicode scalar in U+ hexadecimal notation");
		}
		text.remove_prefix(2);
		const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 16);
		if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || value > 0x10FFFFu || (value >= 0xD800u && value <= 0xDFFFu))
		{
			throw spk::Exception("Invalid Unicode scalar");
		}
		return static_cast<char32_t>(value);
	}
}

namespace spk
{
	Macro::Executor::Executor()
	{
		const auto insert = [this](EventRecord record) {
			if (!_window.has_value())
			{
				throw spk::Exception("Macro command requires an active target window");
			}
			_window->insertEventRecord(std::move(record));
		};
		_commandParser.addCommand({
			.name = "keyPress",
			.description = "Enqueue a keyboard press",
			.parameters = {{.name = "key", .description = "Keyboard key name", .defaultValues = {}}},
			.callback = [insert](const CommandParser::Invocation &invocation) {
				KeyPressedRecord record{};
				record.key = key(invocation.get("key").front());
				insert(record);
			},
		});
		_commandParser.addCommand({
			.name = "keyRelease",
			.description = "Enqueue a keyboard release",
			.parameters = {{.name = "key", .description = "Keyboard key name", .defaultValues = {}}},
			.callback = [insert](const CommandParser::Invocation &invocation) {
				KeyReleasedRecord record{};
				record.key = key(invocation.get("key").front());
				insert(record);
			},
		});
		_commandParser.addCommand({
			.name = "mouseMove",
			.description = "Enqueue an absolute mouse position in client pixels",
			.parameters = {{.name = "x", .description = "Horizontal position", .defaultValues = {}}, {.name = "y", .description = "Vertical position", .defaultValues = {}}},
			.callback = [insert](const CommandParser::Invocation &invocation) {
				MouseMovedRecord record{};
				record.position = {number<int>(invocation.get("x").front()), number<int>(invocation.get("y").front())};
				insert(record);
			},
		});
		_commandParser.addCommand({
			.name = "mousePress",
			.description = "Enqueue a mouse button press",
			.parameters = {{.name = "button", .description = "Left, Right or Middle", .defaultValues = {}}},
			.callback = [insert](const CommandParser::Invocation &invocation) {
				MouseButtonPressedRecord record{};
				record.button = button(invocation.get("button").front());
				insert(record);
			},
		});
		_commandParser.addCommand({
			.name = "mouseRelease",
			.description = "Enqueue a mouse button release",
			.parameters = {{.name = "button", .description = "Left, Right or Middle", .defaultValues = {}}},
			.callback = [insert](const CommandParser::Invocation &invocation) {
				MouseButtonReleasedRecord record{};
				record.button = button(invocation.get("button").front());
				insert(record);
			},
		});
		_commandParser.addCommand({
			.name = "mouseDoubleClick",
			.description = "Enqueue a mouse double-click event",
			.parameters = {{.name = "button", .description = "Left, Right or Middle", .defaultValues = {}}},
			.callback = [insert](const CommandParser::Invocation &invocation) {
				MouseButtonDoubleClickedRecord record{};
				record.button = button(invocation.get("button").front());
				insert(record);
			},
		});
		_commandParser.addCommand({
			.name = "mouseScroll",
			.description = "Enqueue horizontal and vertical mouse wheel deltas",
			.parameters = {{.name = "x", .description = "Horizontal delta", .defaultValues = {}}, {.name = "y", .description = "Vertical delta", .defaultValues = {}}},
			.callback = [insert](const CommandParser::Invocation &invocation) {
				MouseWheelScrolledRecord record{};
				record.value = {number<float>(invocation.get("x").front()), number<float>(invocation.get("y").front())};
				insert(record);
			},
		});
		_commandParser.addCommand({
			.name = "textInput",
			.description = "Enqueue one Unicode scalar, including whitespace",
			.parameters = {{.name = "glyph", .description = "Unicode scalar such as U+0041 or U+0020", .defaultValues = {}}},
			.callback = [insert](const CommandParser::Invocation &invocation) {
				TextInputRecord record{};
				record.glyph = glyph(invocation.get("glyph").front());
				insert(record);
			},
		});
		_commandParser.addCommand({
			.name = "wait",
			.description = "Wait in real time on the calling thread",
			.parameters = {{.name = "milliseconds", .description = "Non-negative integer duration", .defaultValues = {}}},
			.callback = [this](const CommandParser::Invocation &invocation) {
				if (!_window.has_value())
				{
					throw spk::Exception("Macro command requires an active target window");
				}
				const auto duration = number<std::chrono::milliseconds::rep>(invocation.get("milliseconds").front());
				const auto available = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::time_point::max() - std::chrono::steady_clock::now()).count();
				if (duration < 0 || duration > available)
				{
					throw spk::Exception("Wait duration is negative or exceeds the steady clock range");
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(duration));
			},
		});
	}

	CommandParser &Macro::Executor::commandParser() noexcept
	{
		return _commandParser;
	}

	const CommandParser &Macro::Executor::commandParser() const noexcept
	{
		return _commandParser;
	}

	void Macro::Executor::execute(const Macro &macro, Window &window)
	{
		if (_window.has_value())
		{
			throw spk::Exception("Macro executor cannot be reentered");
		}
		const auto inputs = macro._inputs;
		if (inputs == nullptr)
		{
			throw spk::Exception("Cannot execute a moved-from macro");
		}
		_window.emplace(window);
		const auto requireOpenTarget = [this] {
			if (_window->isClosing() || _window->isClosed())
			{
				throw spk::Exception("Macro target window is closing or closed");
			}
		};
		try
		{
			requireOpenTarget();
			for (std::size_t index = 0; index < inputs->size(); ++index)
			{
				try
				{
					const auto result = _commandParser.execute((*inputs)[index]);
					if (result.status != CommandParser::Status::Accepted)
					{
						throw spk::Exception(result.status == CommandParser::Status::UnknownCommand ? "Unknown macro command" : "Invalid macro command arguments; parameter [" + result.parameter + "]");
					}
					requireOpenTarget();
				} catch (...)
				{
					throw spk::Exception("Macro command " + std::to_string(index + 1) + " [" + (*inputs)[index] + "] failed", std::current_exception());
				}
			}
		} catch (...)
		{
			_window.reset();
			throw;
		}
		_window.reset();
	}
}
