#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

#include "graphics/opengl/index_buffer.hpp"

TEST(BufferCPUStorageTest, AppendsAcrossStorageUnitsPreserveBytesAndResizeZeroesNewBytes)
{
	spk::ByteStream stream;
	spk::IndexBuffer buffer;
	buffer.setType(spk::IndexBuffer::Type::UnsignedByte);
	buffer.bind(stream);
	std::vector<std::uint8_t> expected;
	for (std::uint8_t size = 1; size <= 65; ++size)
	{
		const std::vector<std::uint8_t> bytes(size, size);
		spk::ByteStream::Writer writer(stream);
		writer.append(bytes.data(), bytes.size());
		stream = std::move(writer).build();
		buffer.bind(stream);
		expected.insert(expected.end(), bytes.begin(), bytes.end());
		const auto actual = buffer.cast<std::uint8_t>();
		EXPECT_EQ(std::vector<std::uint8_t>(actual.begin(), actual.end()), expected);
	}

	spk::ByteStream::Writer writer(stream);
	writer.resize(3);
	const std::array<std::uint8_t, 3> tail{91, 92, 93};
	writer.append(tail.data(), tail.size());
	expected.resize(3);
	expected.insert(expected.end(), tail.begin(), tail.end());
	writer.resize(67);
	expected.resize(67, 0);
	stream = std::move(writer).build();
	buffer.bind(stream);
	const auto actual = buffer.cast<std::uint8_t>();
	EXPECT_EQ(std::vector<std::uint8_t>(actual.begin(), actual.end()), expected);

	spk::ByteStream::Writer cleared(stream);
	cleared.clear();
	cleared.resize(67);
	buffer.bind(std::move(cleared).build());
	for (const auto byte : buffer.cast<std::uint8_t>())
	{
		EXPECT_EQ(byte, 0);
	}
}
