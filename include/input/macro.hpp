#pragma once

#include <memory>
#include <string>
#include <vector>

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
}
