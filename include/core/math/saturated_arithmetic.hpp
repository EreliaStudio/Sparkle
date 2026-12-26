#pragma once

#include <limits>
#include <type_traits>

namespace spk
{
	template <typename TType>
		requires std::is_arithmetic_v<TType>
	[[nodiscard]] constexpr TType saturatedAdd(TType lhs, TType rhs)
	{
		if constexpr (!std::is_integral_v<TType>)
		{
			return lhs + rhs;
		}
		else if constexpr (std::is_unsigned_v<TType>)
		{
			return rhs > std::numeric_limits<TType>::max() - lhs ? std::numeric_limits<TType>::max() : static_cast<TType>(lhs + rhs);
		}
		else
		{
			if (rhs > 0 && lhs > std::numeric_limits<TType>::max() - rhs)
			{
				return std::numeric_limits<TType>::max();
			}
			if (rhs < 0 && lhs < std::numeric_limits<TType>::lowest() - rhs)
			{
				return std::numeric_limits<TType>::lowest();
			}
			return static_cast<TType>(lhs + rhs);
		}
	}

	template <typename TType>
		requires std::is_arithmetic_v<TType>
	[[nodiscard]] constexpr TType saturatedSubtract(TType lhs, TType rhs)
	{
		if constexpr (!std::is_integral_v<TType>)
		{
			return lhs - rhs;
		}
		else if constexpr (std::is_unsigned_v<TType>)
		{
			return lhs < rhs ? 0 : static_cast<TType>(lhs - rhs);
		}
		else
		{
			if (rhs > 0 && lhs < std::numeric_limits<TType>::lowest() + rhs)
			{
				return std::numeric_limits<TType>::lowest();
			}
			if (rhs < 0 && lhs > std::numeric_limits<TType>::max() + rhs)
			{
				return std::numeric_limits<TType>::max();
			}
			return static_cast<TType>(lhs - rhs);
		}
	}
}
