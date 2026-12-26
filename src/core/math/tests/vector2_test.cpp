#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <set>
#include <sstream>
#include <type_traits>
#include <unordered_set>

#include "core/math/vector2.hpp"

namespace
{
	static_assert(std::is_same_v<spk::Vector2::value_type, float_t>);
	static_assert(std::is_same_v<spk::Vector2Int::value_type, std::int32_t>);
	static_assert(std::is_same_v<spk::Vector2UInt::value_type, std::uint32_t>);

	TEST(Vector2Test, StandardUsageConstructsConvertsAndPerformsComponentWiseArithmetic)
	{
		spk::Vector2 first{1.5f, -2.0f};
		const spk::Vector2 second{2.0f, 4.0f};

		EXPECT_EQ(first + second, spk::Vector2(3.5f, 2.0f));
		EXPECT_EQ(first - second, spk::Vector2(-0.5f, -6.0f));
		EXPECT_EQ(first * second, spk::Vector2(3.0f, -8.0f));
		EXPECT_EQ(first / second, spk::Vector2(0.75f, -0.5f));

		first += second;
		EXPECT_EQ(first, spk::Vector2(3.5f, 2.0f));
		first -= second;
		EXPECT_EQ(first, spk::Vector2(1.5f, -2.0f));
		first *= second;
		EXPECT_EQ(first, spk::Vector2(3.0f, -8.0f));
		first /= second;
		EXPECT_EQ(first, spk::Vector2(1.5f, -2.0f));

		const spk::Vector2Int converted(first);
		EXPECT_EQ(converted, spk::Vector2Int(1, -2));
	}

	TEST(Vector2Test, SignedAndUnsignedAliasesUseNativeComponentArithmetic)
	{
		spk::Vector2Int signedValue{12, -18};
		const spk::Vector2Int signedOperand{3, 6};
		EXPECT_EQ(signedValue / signedOperand, spk::Vector2Int(4, -3));
		signedValue += spk::Vector2Int{-2, 8};
		EXPECT_EQ(signedValue, spk::Vector2Int(10, -10));

		spk::Vector2UInt unsignedValue{12u, 18u};
		const spk::Vector2UInt unsignedOperand{3u, 6u};
		EXPECT_EQ(unsignedValue / unsignedOperand, spk::Vector2UInt(4u, 3u));
		unsignedValue *= spk::Vector2UInt{2u, 3u};
		EXPECT_EQ(unsignedValue, spk::Vector2UInt(24u, 54u));
	}

	TEST(Vector2Test, DefaultConstructionProducesZeroVector)
	{
		EXPECT_EQ(spk::Vector2{}, spk::Vector2(0.0f, 0.0f));
		EXPECT_EQ(spk::Vector2Int{}, spk::Vector2Int(0, 0));
		EXPECT_EQ(spk::Vector2UInt{}, spk::Vector2UInt(0u, 0u));
	}

	TEST(Vector2Test, ConversionUsesNativeStaticCastSemantics)
	{
		const spk::Vector2 source{3.75f, -8.25f};
		const spk::Vector2Int integers(source);
		const spk::Vector2 roundTrip(integers);

		EXPECT_EQ(integers, spk::Vector2Int(3, -8));
		EXPECT_EQ(roundTrip, spk::Vector2(3.0f, -8.0f));
	}

	TEST(Vector2Test, DataArrayAliasesNamedComponents)
	{
		spk::Vector2Int value{4, 9};

		EXPECT_EQ(value.data[0], value.x);
		EXPECT_EQ(value.data[1], value.y);

		value.data[0] = -7;
		value.data[1] = 12;

		EXPECT_EQ(value.x, -7);
		EXPECT_EQ(value.y, 12);
	}

	TEST(Vector2Test, EqualityComparesBothComponents)
	{
		EXPECT_EQ(spk::Vector2Int(1, 2), spk::Vector2Int(1, 2));
		EXPECT_NE(spk::Vector2Int(1, 2), spk::Vector2Int(2, 1));
	}

	TEST(Vector2Test, ThreeWayComparisonUsesLexicographicalComponentOrder)
	{
		EXPECT_LT(spk::Vector2Int(1, 9), spk::Vector2Int(2, 0));
		EXPECT_LT(spk::Vector2Int(1, 2), spk::Vector2Int(1, 3));
		EXPECT_GT(spk::Vector2Int(2, 0), spk::Vector2Int(1, 9));
		EXPECT_EQ((spk::Vector2Int(1, 2) <=> spk::Vector2Int(1, 2)), std::strong_ordering::equal);
	}

	TEST(Vector2Test, HashSupportsOrderedAndUnorderedAssociativeContainers)
	{
		const std::set<spk::Vector2Int> ordered = {{2, 0}, {1, 3}, {1, 2}};
		const std::unordered_set<spk::Vector2Int> unordered = {{1, 2}, {1, 2}, {2, 1}};
		const std::unordered_set<spk::Vector2> floating = {{1.5f, 2.5f}, {1.5f, 2.5f}};

		EXPECT_EQ(*ordered.begin(), spk::Vector2Int(1, 2));
		EXPECT_EQ(unordered.size(), 2u);
		EXPECT_TRUE(unordered.contains({2, 1}));
		EXPECT_EQ(floating.size(), 1u);
	}

	TEST(Vector2Test, FractionalAndNegativeFloatingPointValuesArePreserved)
	{
		const spk::Vector2 value{-0.25f, 0.125f};

		EXPECT_FLOAT_EQ(value.x, -0.25f);
		EXPECT_FLOAT_EQ(value.y, 0.125f);
	}

	TEST(Vector2Test, ExtremaCanBeStoredWithoutPerformingOverflowingArithmetic)
	{
		const spk::Vector2Int signedExtrema{
			std::numeric_limits<std::int32_t>::lowest(),
			std::numeric_limits<std::int32_t>::max()};
		const spk::Vector2UInt unsignedExtrema{
			0u,
			std::numeric_limits<std::uint32_t>::max()};

		EXPECT_EQ(signedExtrema.x, std::numeric_limits<std::int32_t>::lowest());
		EXPECT_EQ(signedExtrema.y, std::numeric_limits<std::int32_t>::max());
		EXPECT_EQ(unsignedExtrema.x, 0u);
		EXPECT_EQ(unsignedExtrema.y, std::numeric_limits<std::uint32_t>::max());
	}

	TEST(Vector2Test, StreamsUsingParenthesizedCommaSeparatedComponents)
	{
		std::ostringstream stream;
		stream << spk::Vector2Int{-3, 7};

		EXPECT_EQ(stream.str(), "(-3, 7)");
	}

	TEST(Vector2Test, ToJSONSerializesComponentsAsArray)
	{
		const spk::Vector2 value{1.5f, -2.25f};

		const spk::JSON::Value json = value.toJSON();
		const auto &array = json.asArray();

		ASSERT_EQ(array.size(), 2u);
		EXPECT_FLOAT_EQ(array[0].as<float>(), 1.5f);
		EXPECT_FLOAT_EQ(array[1].as<float>(), -2.25f);
	}

	TEST(Vector2Test, FromJSONDeserializesComponentsFromArray)
	{
		spk::JSON::Value json = spk::JSON::Value::array();
		json.pushBack(1.5f);
		json.pushBack(-2.25f);

		const spk::Vector2 value = spk::Vector2::fromJSON(json);

		EXPECT_EQ(value, spk::Vector2(1.5f, -2.25f));
	}

	TEST(Vector2Test, FromJSONAcceptsNamedCoordinates)
	{
		const spk::JSON::Value json = spk::JSON::Value::fromString(R"({"y":-2.25,"x":1.5})");

		EXPECT_EQ(spk::Vector2::fromJSON(json), spk::Vector2(1.5f, -2.25f));
		EXPECT_EQ(spk::Vector2(json), spk::Vector2(1.5f, -2.25f));
		EXPECT_EQ(json.as<spk::Vector2>(), spk::Vector2(1.5f, -2.25f));
		EXPECT_EQ(
			spk::Vector2UInt::fromJSON(spk::JSON::Value::fromString(R"({"x":3,"y":5})")),
			(spk::Vector2UInt{3, 5}));
	}

	TEST(Vector2Test, FromJSONRejectsMalformedCoordinates)
	{
		using spk::JSON::Value;

		EXPECT_THROW((void)spk::Vector2::fromJSON(Value::fromString("[1]")), std::runtime_error);
		EXPECT_THROW((void)spk::Vector2::fromJSON(Value::fromString("[1,2,3]")), std::runtime_error);
		EXPECT_THROW((void)spk::Vector2::fromJSON(Value::fromString(R"({"x":1})")), std::runtime_error);
		EXPECT_THROW((void)spk::Vector2::fromJSON(Value::fromString(R"({"x":1,"y":2,"z":3})")), std::runtime_error);
		EXPECT_THROW((void)spk::Vector2::fromJSON(Value::fromString(R"({"x":"bad","y":2})")), std::runtime_error);
		EXPECT_THROW((void)spk::Vector2UInt::fromJSON(Value::fromString(R"({"x":-1,"y":2})")), std::runtime_error);
		EXPECT_THROW(spk::Vector2(Value::fromString(R"({"x":1})")), std::runtime_error);
	}

	TEST(Vector2Test, ConstructorFromJSONDeserializesComponentsFromArray)
	{
		spk::JSON::Value json = spk::JSON::Value::array();
		json.pushBack(3.5f);
		json.pushBack(-4.25f);

		const spk::Vector2 value = spk::Vector2(json);

		EXPECT_EQ(value, spk::Vector2(3.5f, -4.25f));
	}

	TEST(Vector2Test, JSONRoundTripPreservesValue)
	{
		const spk::Vector2 original{3.25f, -7.5f};

		const spk::Vector2 result =
			spk::Vector2::fromJSON(original.toJSON());

		EXPECT_EQ(result, original);
	}
}
