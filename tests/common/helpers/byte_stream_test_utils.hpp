#pragma once

#include "core/container/byte_stream.hpp"

namespace sparkle_test
{
	template <typename T>
	T readValue(spk::ByteStream::Reader &reader)
	{
		T result{};
		reader >> result;
		return result;
	}

	template <typename T>
	T readValue(spk::ByteStream::Reader &&reader)
	{
		return readValue<T>(reader);
	}

	template <typename T>
	T readAtValue(const spk::ByteStream::Reader &reader, std::size_t offset)
	{
		T result{};
		reader.readAt(offset, &result, sizeof(result));
		return result;
	}

	template <typename T>
	T peekValue(const spk::ByteStream::Reader &reader)
	{
		return readAtValue<T>(reader, reader.readOffset());
	}
}
