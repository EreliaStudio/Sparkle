#include <gtest/gtest.h>

#include "core/container/byte_stream.hpp"
#include "core/container/byte_view.hpp"

#include <array>
#include <cstdint>
#include <utility>

TEST(ByteViewTest, RejectsIncompatibleSizeAndAlignment)
{
	spk::ByteStream::Writer writer;
	writer.resize(3);
	EXPECT_THROW((void)spk::byteView<std::uint32_t>(writer.data()), spk::Exception);
	writer.resize(8);
	EXPECT_THROW((void)spk::byteView<std::uint32_t>(writer.data().subspan(1, 4)), spk::Exception);
}

TEST(ByteViewTest, SupportsAlignedNativeDataAfterGrowthAndPublication)
{
	struct alignas(16) Value
	{
		std::array<std::uint32_t, 4> elements;
	};

	spk::ByteStream::Writer writer;
	writer << Value{{1, 2, 3, 4}};
	writer.resize(4096 * sizeof(Value));
	EXPECT_EQ(reinterpret_cast<std::uintptr_t>(writer.data().data()) % alignof(Value), 0u);
	auto values = spk::byteView<Value>(writer.data());
	EXPECT_EQ(values[0].elements[3], 4u);
	values[4095].elements[0] = 123u;
	const auto stream = std::move(writer).build();
	EXPECT_EQ(reinterpret_cast<std::uintptr_t>(stream.data().data()) % alignof(Value), 0u);
	EXPECT_EQ(spk::byteView<const Value>(stream.data())[4095].elements[0], 123u);
}
