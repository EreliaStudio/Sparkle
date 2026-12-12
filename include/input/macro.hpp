#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/window.hpp"
#include "system/command_parser.hpp"

namespace spk
{
	class Macro
	{
	public:
		class Builder;
		class Executor;

		using Input = std::string;
		using InputContainer = std::vector<Input>;

	private:
		std::shared_ptr<const InputContainer> _inputs;

		explicit Macro(InputContainer inputs);
	};

	class Macro::Builder
	{
	private:
		InputContainer _inputs;

	public:
		void add(Input input);
		[[nodiscard]] Macro build();
	};

	class Macro::Executor
	{
	private:
		CommandParser _commandParser;
		std::optional<Window> _window;

	public:
		Executor();
		Executor(const Executor &) = delete;
		Executor(Executor &&) = delete;
		Executor &operator=(const Executor &) = delete;
		Executor &operator=(Executor &&) = delete;

		[[nodiscard]] CommandParser &commandParser() noexcept;
		[[nodiscard]] const CommandParser &commandParser() const noexcept;

		void execute(const Macro &macro, Window &window);
	};
}
