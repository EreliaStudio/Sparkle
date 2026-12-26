#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "core/base/exception.hpp"

namespace spk
{
	// A non-owning typed view of native binary data, not a serialization operation.
	template <typename T, typename TByte>
	[[nodiscard]] std::span<T> byteView(std::span<TByte> bytes)
	{
		static_assert(std::is_same_v<std::remove_const_t<TByte>, std::byte>);
		static_assert(std::is_trivially_copyable_v<T>);
		static_assert(!std::is_volatile_v<T>);
#if defined(__cpp_lib_is_implicit_lifetime)
		static_assert(std::is_implicit_lifetime_v<T>);
#endif
		static_assert(!std::is_const_v<TByte> || std::is_const_v<T>);
		if (bytes.size() % sizeof(T) != 0 || reinterpret_cast<std::uintptr_t>(bytes.data()) % alignof(T) != 0)
		{
			throw spk::Exception("Binary data is incompatible with the requested type");
		}
		return {reinterpret_cast<T *>(bytes.data()), bytes.size() / sizeof(T)};
	}
}
