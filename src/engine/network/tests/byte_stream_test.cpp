#include "core/base/exception.hpp"
#include "byte_stream_test_utils.hpp"
#include "core/container/byte_stream.hpp"
#include "core/container/byte_view.hpp"
#include "engine/network/message.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <gtest/gtest.h>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
	template <typename T>
	concept WritableReader = requires(T reader, std::uint32_t number) {
		reader << number;
	};
}

TEST(ByteStream, SerializeScalarAndString)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{17} << std::string("example");
	const auto bytes = std::move(writer).build();
	auto reader = bytes.reader();
	std::uint32_t value = 0;
	std::string text;
	reader >> value >> text;
	EXPECT_EQ(value, 17u);
	EXPECT_EQ(text, "example");
	EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteStream, ReaderRetainsStorageAfterOwnerDestruction)
{
	spk::ByteStream::Reader slice = [] {
		spk::ByteStream::Writer writer;
		writer << std::uint32_t{42};
		return std::move(writer).build().reader();
	}();
	std::uint32_t value = 0;
	slice >> value;
	EXPECT_EQ(value, 42u);
}

TEST(ByteStream, SubreadersHaveIndependentRelativeCursors)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{1} << std::uint32_t{2} << std::uint32_t{3};
	const auto bytes = std::move(writer).build();
	auto parent = bytes.reader(4, 12);
	auto first = parent.subreader(0, 4);
	auto second = parent.subreader(4, 8);
	std::uint32_t a = 0;
	std::uint32_t b = 0;
	first >> a;
	second >> b;
	EXPECT_EQ(a, 2u);
	EXPECT_EQ(b, 3u);
	EXPECT_EQ(parent.readOffset(), 0u);
}

TEST(ByteStream, RefusesReadsOutsideReaderWithoutAdvancingCursor)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{1};
	auto bytes = std::move(writer).build();
	auto reader = bytes.reader();
	std::uint64_t value = 0;
	EXPECT_THROW(reader >> value, spk::Exception);
	EXPECT_EQ(reader.readOffset(), 0u);
	EXPECT_THROW(reader.skip(5), spk::Exception);
	EXPECT_THROW(reader.seek(5), spk::Exception);
}

TEST(ByteStream, RejectsInvalidParentAndNestedBounds)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{1};
	auto bytes = std::move(writer).build();
	EXPECT_THROW((void)bytes.reader(3, 2), spk::Exception);
	EXPECT_THROW((void)bytes.reader(0, 5), spk::Exception);
	auto reader = bytes.reader();
	EXPECT_THROW((void)reader.subreader(4, 5), spk::Exception);
}

TEST(ByteStream, ReaderIsNotWritable)
{
	static_assert(!WritableReader<spk::ByteStream::Reader>);
	SUCCEED();
}

TEST(ByteStream, MessagePayloadSharesStorageWithoutCopying)
{
	spk::Message::Writer writer(12);
	writer << std::uint32_t{73};
	auto message = std::move(writer).build();
	auto bytes = message.payload();
	ASSERT_EQ(bytes.size(), message.size());
	EXPECT_EQ(bytes.data().data(), message.data().data());
	std::uint32_t value = 0;
	bytes.reader() >> value;
	EXPECT_EQ(value, 73u);
}

TEST(ByteStream, MessageReadersOutliveMessage)
{
	spk::ByteStream::Reader slice = [] {
		spk::Message::Writer writer(12);
		writer << std::uint32_t{73};
		auto message = std::move(writer).build();
		return message.payload().reader();
	}();
	std::uint32_t value = 0;
	slice >> value;
	EXPECT_EQ(value, 73u);
}

TEST(ByteStream, EmptyReaderIsSafe)
{
	spk::ByteStream stream;
	auto slice = stream.reader();
	EXPECT_EQ(slice.size(), 0u);
	EXPECT_EQ(slice.remaining(), 0u);
	EXPECT_THROW(slice.skip(1), spk::Exception);
}

TEST(ByteStream, ReadersShareBytesButNotReadPosition)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{7} << std::uint32_t{8};
	auto stream = std::move(writer).build();
	auto first = stream.reader();
	auto second = stream.reader();
	std::uint32_t value = 0;
	first >> value;
	EXPECT_EQ(value, 7u);
	EXPECT_EQ(first.readOffset(), 4u);
	EXPECT_EQ(second.readOffset(), 0u);
	second >> value;
	EXPECT_EQ(value, 7u);
}

TEST(ByteStream, CopiedByteStreamsShareTheSameImmutableBuffer)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{99};
	auto original = std::move(writer).build();
	auto copy = original;
	EXPECT_EQ(original.data().data(), copy.data().data());
}

TEST(ByteStream, SerializeTrivialStructAsRawBytes)
{
	struct Value
	{
		std::uint32_t id;
		float x;
	};
	const Value original{42, 2.5f};
	spk::ByteStream::Writer writer;
	writer << original;
	const auto bytes = std::move(writer).build();
	auto reader = bytes.reader();
	Value decoded{};
	reader >> decoded;
	EXPECT_EQ(decoded.id, original.id);
	EXPECT_FLOAT_EQ(decoded.x, original.x);
	EXPECT_EQ(bytes.size(), sizeof(Value));
}

TEST(ByteStream, AppendAndEditRawBytes)
{
	spk::ByteStream::Writer writer;
	const std::uint32_t first = 7, second = 8, replacement = 11;
	writer.append(&first, sizeof(first));
	writer.append(&second, sizeof(second));
	writer.edit(0, &replacement, sizeof(replacement));
	const auto bytes = std::move(writer).build();
	auto reader = bytes.reader();
	EXPECT_EQ(sparkle_test::readValue<std::uint32_t>(reader), 11u);
	EXPECT_EQ(sparkle_test::readValue<std::uint32_t>(reader), 8u);
}

TEST(ByteStream, ReadAtAndPeekDoNotAdvanceCursor)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{10} << std::uint32_t{20};
	const auto bytes = std::move(writer).build();
	auto reader = bytes.reader();
	EXPECT_EQ(sparkle_test::peekValue<std::uint32_t>(reader), 10u);
	EXPECT_EQ(sparkle_test::readAtValue<std::uint32_t>(reader, 4), 20u);
	EXPECT_EQ(reader.readOffset(), 0u);
	EXPECT_EQ(sparkle_test::readValue<std::uint32_t>(reader), 10u);
	EXPECT_EQ(reader.readOffset(), 4u);
}

TEST(ByteStream, StringUsesOriginalMessageWireFormat)
{
	const std::string source{"abc\0def", 7};
	spk::ByteStream::Writer writer;
	writer << source;
	const auto bytes = std::move(writer).build();
	auto reader = bytes.reader();
	EXPECT_EQ(sparkle_test::readValue<std::uint32_t>(reader), 7u);
	reader.reset();
	std::string result;
	reader >> result;
	EXPECT_EQ(result, source);
	EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteStream, InvalidStringLengthDoesNotAllocate)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{1000} << std::uint16_t{9};
	const auto bytes = std::move(writer).build();
	auto reader = bytes.reader();
	std::string result("unchanged");
	EXPECT_THROW(reader >> result, spk::Exception);
	EXPECT_EQ(result, "unchanged");
}

TEST(ByteStream, RawAppendAndWritableData)
{
	const std::array<std::byte, 4> bytes{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
	spk::ByteStream::Writer writer;
	writer.append(bytes.data(), bytes.size());
	writer.append(nullptr, 0);
	writer.data()[0] = std::byte{42};
	const auto stored = std::move(writer).build();
	EXPECT_EQ(stored.data()[0], std::byte{42});
	EXPECT_EQ(stored.size(), bytes.size());
}

TEST(ByteStream, TruncatedReadDoesNotAdvanceReader)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{1};
	const auto bytes = std::move(writer).build();
	auto reader = bytes.reader();
	EXPECT_THROW((void)sparkle_test::readValue<std::uint64_t>(reader), spk::Exception);
	EXPECT_EQ(reader.readOffset(), 0u);
}

TEST(ByteStream, UniqueWriterReusesBufferAfterRebuild)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{12};
	auto stream = std::move(writer).build();
	const auto *original = stream.data().data();
	spk::ByteStream::Writer rebuild(std::move(stream));
	EXPECT_EQ(rebuild.data().data(), original);
	const std::uint32_t replacement = 34;
	rebuild.edit(0, &replacement, sizeof(replacement));
	const auto result = std::move(rebuild).build();
	EXPECT_EQ(sparkle_test::readValue<std::uint32_t>(result.reader()), 34u);
}

TEST(ByteStream, SharedBufferUsesCopyOnWrite)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{12};
	auto stream = std::move(writer).build();
	const auto copy = stream;
	spk::ByteStream::Writer rebuild(std::move(stream));
	const std::uint32_t replacement = 34;
	rebuild.edit(0, &replacement, sizeof(replacement));
	EXPECT_EQ(sparkle_test::readValue<std::uint32_t>(copy.reader()), 12u);
	EXPECT_EQ(sparkle_test::readValue<std::uint32_t>(std::move(rebuild).build().reader()), 34u);
}

TEST(ByteStream, ExplicitCapacityAndGrowthUseCapacityPool)
{
	spk::ByteStream::Writer writer;
	EXPECT_EQ(writer.capacity(), 0u);
	writer.reserve(65);
	EXPECT_EQ(writer.capacity(), 128u);
	EXPECT_TRUE(writer.empty());
	writer << std::uint32_t{42};
	const auto *first = writer.data().data();
	writer.reserve(129);
	EXPECT_EQ(writer.capacity(), 256u);
	EXPECT_NE(writer.data().data(), first);
	std::uint32_t value = 0;
	std::memcpy(&value, writer.data().data(), sizeof(value));
	EXPECT_EQ(value, 42u);
	spk::ByteStream::Writer recycled(65);
	recycled.resize(1);
	EXPECT_EQ(recycled.data().data(), first);
}

TEST(ByteStream, ResizePreservesPrefixAndZerosNewBytesByDefault)
{
	spk::ByteStream::Writer writer(64);
	writer.resize(4);
	writer.data()[0] = std::byte{7};
	writer.resize(2);
	writer.resize(8);
	EXPECT_EQ(writer.data()[0], std::byte{7});
	for (std::size_t i = 1; i < writer.size(); ++i)
	{
		EXPECT_EQ(writer.data()[i], std::byte{0});
	}
	writer.resize(16, spk::ByteStream::Writer::Initialization::Uninitialized);
	std::memset(writer.data().data() + 8, 3, 8);
	EXPECT_EQ(std::move(writer).build().data()[15], std::byte{3});
}

TEST(ByteStream, WriterCopyLoadAndPublicationDoNotAliasWritableStorage)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{12};
	const auto *original = writer.data().data();
	const auto stream = std::move(writer).build();
	EXPECT_EQ(stream.data().data(), original);
	EXPECT_THROW(writer.resize(4), spk::Exception);
	EXPECT_THROW((void)writer.data(), spk::Exception);
	EXPECT_THROW((void)std::move(writer).build(), spk::Exception);
	spk::ByteStream::Writer copy(stream);
	EXPECT_NE(copy.data().data(), original);
	copy.data()[0] = std::byte{99};
	copy.load(stream);
	EXPECT_EQ(copy.data()[0], stream.data()[0]);
	EXPECT_EQ(stream.data().data(), original);
}

TEST(ByteStream, SelfAppendSurvivesCapacityGrowth)
{
	spk::ByteStream::Writer writer(4);
	writer << std::uint32_t{123};
	writer.append(writer.data().data(), writer.size());
	auto reader = std::move(writer).build().reader();
	std::uint32_t first = 0;
	std::uint32_t second = 0;
	reader >> first >> second;
	EXPECT_EQ(first, 123u);
	EXPECT_EQ(second, first);
}

TEST(ByteStream, MovingSharedPublicationPreservesLiveReader)
{
	spk::ByteStream::Writer writer;
	writer << std::uint32_t{73};
	auto stream = std::move(writer).build();
	auto reader = stream.reader();
	spk::ByteStream::Writer next(std::move(stream));
	EXPECT_TRUE(stream.empty());
	const std::uint32_t replacement = 99;
	next.edit(0, &replacement, sizeof(replacement));
	std::uint32_t original = 0;
	reader >> original;
	EXPECT_EQ(original, 73u);
}

TEST(ByteStream, GrownAllocationRecyclesOnlyAfterLastReaderReleasesIt)
{
	const std::byte *address = nullptr;
	{
		spk::ByteStream::Writer writer(64);
		writer.resize(1025);
		ASSERT_EQ(writer.capacity(), 2048u);
		auto stream = std::move(writer).build();
		address = stream.data().data();
		auto reader = stream.reader();
		stream = {};
		spk::ByteStream::Writer occupied(1025);
		occupied.resize(1);
		EXPECT_NE(occupied.data().data(), address);
		EXPECT_EQ(reader.data().data(), address);
		// Release the reader while the competing allocation is still alive.
		reader = spk::ByteStream{}.reader();
		spk::ByteStream::Writer recycled(1025);
		recycled.resize(1);
		EXPECT_EQ(recycled.data().data(), address);
	}
}

TEST(ByteStream, WriterRejectsOutOfBoundsEditWithoutGrowing)
{
	spk::ByteStream::Writer writer;
	writer.resize(10);
	const std::uint32_t replacement = 42;
	EXPECT_THROW(writer.edit(8, &replacement, sizeof(replacement)), spk::Exception);
	EXPECT_EQ(writer.size(), 10u);
	EXPECT_THROW(writer.edit(11, nullptr, 0), spk::Exception);
	EXPECT_NO_THROW(writer.edit(10, nullptr, 0));
}

TEST(ByteStream, WriterMoveTransfersExclusiveStorageAndInvalidatesSource)
{
	spk::ByteStream::Writer source;
	source << std::uint32_t{12};
	const auto *address = source.data().data();
	spk::ByteStream::Writer destination(std::move(source));
	EXPECT_EQ(destination.data().data(), address);
	EXPECT_THROW((void)source.size(), spk::Exception);
	const auto published = std::move(destination).build();
	EXPECT_EQ(sparkle_test::readValue<std::uint32_t>(published.reader()), 12u);
}

TEST(ByteStream, EmptyPublicationIsSafeAndWriterIsConsumed)
{
	spk::ByteStream::Writer writer;
	const auto stream = std::move(writer).build();
	EXPECT_TRUE(stream.empty());
	EXPECT_THROW((void)writer.size(), spk::Exception);
	EXPECT_THROW((void)std::move(writer).build(), spk::Exception);
}

TEST(ByteStream, RejectsCapacityOverflow)
{
	spk::ByteStream::Writer writer;
	EXPECT_THROW(writer.reserve(std::numeric_limits<std::size_t>::max()), spk::Exception);
}

TEST(ByteStream, AppendsAcrossStorageUnitsPreserveBytesAndResizeZeroesNewBytes)
{
	spk::ByteStream stream;
	std::vector<std::uint8_t> expected;
	for (std::uint8_t size = 1; size <= 65; ++size)
	{
		const std::vector<std::uint8_t> bytes(size, size);
		spk::ByteStream::Writer writer(stream);
		writer.append(bytes.data(), bytes.size());
		stream = std::move(writer).build();
		expected.insert(expected.end(), bytes.begin(), bytes.end());
		const auto actual = spk::byteView<const std::uint8_t>(stream.data());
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
	const auto actual = spk::byteView<const std::uint8_t>(stream.data());
	EXPECT_EQ(std::vector<std::uint8_t>(actual.begin(), actual.end()), expected);

	spk::ByteStream::Writer cleared(stream);
	cleared.clear();
	cleared.resize(67);
	stream = std::move(cleared).build();
	for (const auto byte : spk::byteView<const std::uint8_t>(stream.data()))
	{
		EXPECT_EQ(byte, 0);
	}
}
