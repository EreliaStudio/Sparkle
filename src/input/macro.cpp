#include "input/macro.hpp"

#include <utility>

namespace spk
{
	Macro::Macro(InputContainer inputs) :
		_inputs(std::make_shared<const InputContainer>(std::move(inputs)))
	{
	}

	void Macro::Builder::add(Input input)
	{
		_inputs.push_back(std::move(input));
	}

	Macro Macro::Builder::build()
	{
		return Macro(std::exchange(_inputs, {}));
	}
}
