#include <gtest/gtest.h>

#include "core/container/json/reader.hpp"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace json_reader_test
{
	struct FreePoint
	{
		int x = 0;
		int y = 0;

		bool operator==(const FreePoint &) const = default;
	};

	void fromJSON(const spk::JSON::Value &value, FreePoint &point)
	{
		point.x = value.at("x").as<int>();
		point.y = value.at("y").as<int>();
	}

	struct MemberPoint
	{
		int x;
		int y;

		MemberPoint() = delete;
		MemberPoint(int x, int y) :
			x(x),
			y(y)
		{
		}

		[[nodiscard]] static MemberPoint fromJSON(const spk::JSON::Value &value)
		{
			return {
				value.at("x").as<int>(),
				value.at("y").as<int>()};
		}

		bool operator==(const MemberPoint &) const = default;
	};
}

namespace
{
	enum class Mode
	{
		Windowed,
		Fullscreen
	};

	[[nodiscard]] spk::JSON::Value makeDocument()
	{
		spk::JSON::Value root = spk::JSON::Value::object();
		root["name"] = "Sparkle";
		root["enabled"] = true;
		root["count"] = 4;
		root["ratio"] = 1.5;
		root["numbers"] = spk::JSON::Value::array();
		root["numbers"].pushBack(1);
		root["numbers"].pushBack(2);
		root["numbers"].pushBack(3);
		root["fixed"] = spk::JSON::Value::array();
		root["fixed"].pushBack(8);
		root["fixed"].pushBack(9);
		root["mode"] = "windowed";
		root["freePoint"] = spk::JSON::Value::object();
		root["freePoint"]["x"] = 5;
		root["freePoint"]["y"] = 6;
		root["memberPoint"] = spk::JSON::Value::object();
		root["memberPoint"]["x"] = 7;
		root["memberPoint"]["y"] = 8;
		root["child"] = spk::JSON::Value::object();
		root["child"]["value"] = 12;
		root["children"] = spk::JSON::Value::array();
		spk::JSON::Value first = spk::JSON::Value::object();
		first["id"] = 1;
		spk::JSON::Value second = spk::JSON::Value::object();
		second["id"] = 2;
		root["children"].pushBack(std::move(first));
		root["children"].pushBack(std::move(second));
		return root;
	}
}

TEST(JSONReaderTest, StandardUsageReadsScalarsSequencesEnumsChildrenAndCustomTypes)
{
	const spk::JSON::Value document = makeDocument();
	const spk::JSON::Reader reader(document, "config.json");

	EXPECT_EQ(reader.require<std::string>("name"), "Sparkle");
	EXPECT_TRUE(reader.require<bool>("enabled"));
	EXPECT_EQ(reader.require<int>("count"), 4);
	EXPECT_DOUBLE_EQ(reader.require<double>("ratio"), 1.5);
	EXPECT_EQ(reader.require<std::vector<int>>("numbers"), (std::vector<int>{1, 2, 3}));
	EXPECT_EQ((reader.require<std::array<int, 2>>("fixed")), (std::array<int, 2>{8, 9}));
	EXPECT_EQ(reader.require<json_reader_test::FreePoint>("freePoint"), (json_reader_test::FreePoint{5, 6}));
	EXPECT_EQ(reader.require<json_reader_test::MemberPoint>("memberPoint"), (json_reader_test::MemberPoint{7, 8}));

	const std::map<std::string, Mode> modes = {
		{"fullscreen", Mode::Fullscreen},
		{"windowed", Mode::Windowed}};
	EXPECT_EQ(reader.requireEnum<Mode>("mode", modes), Mode::Windowed);

	const spk::JSON::Reader child = reader.child("child");
	EXPECT_EQ(child.require<int>("value"), 12);
	const std::vector<spk::JSON::Reader> children = reader.childArray("children");
	ASSERT_EQ(children.size(), 2u);
	EXPECT_EQ(children[0].require<int>("id"), 1);
	EXPECT_EQ(children[1].require<int>("id"), 2);
}

TEST(JSONReaderTest, OptionalDefaultsApplyOnlyWhenFieldIsAbsent)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["present"] = 3;
	document["wrong"] = "not an integer";
	const spk::JSON::Reader reader(document, "config.json");

	EXPECT_EQ(reader.optional<int>("missing", 99), 99);
	EXPECT_EQ(reader.optional<int>("present", 99), 3);
	EXPECT_THROW((void)reader.optional<int>("wrong", 99), spk::Exception);
}

TEST(JSONReaderTest, ExactFixedArrayArityIsRequired)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["short"] = spk::JSON::Value::array();
	document["short"].pushBack(1);
	document["long"] = spk::JSON::Value::array();
	document["long"].pushBack(1);
	document["long"].pushBack(2);
	document["long"].pushBack(3);
	const spk::JSON::Reader reader(document, "config.json");

	EXPECT_THROW(((void)reader.require<std::array<int, 2>>("short")), spk::Exception);
	EXPECT_THROW(((void)reader.require<std::array<int, 2>>("long")), spk::Exception);
}

TEST(JSONReaderTest, FilePathValueContainsAndPathExtensionAreExposed)
{
	const spk::JSON::Value document = makeDocument();
	const spk::JSON::Reader reader(document, "assets/config.json", "$.settings");

	EXPECT_EQ(reader.file(), "assets/config.json");
	EXPECT_EQ(reader.path(), "$.settings");
	EXPECT_EQ(&reader.value(), &document);
	EXPECT_TRUE(reader.contains("name"));
	EXPECT_FALSE(reader.contains("missing"));
	EXPECT_EQ(reader.pathFor("name"), "$.settings.name");

	const auto child = reader.child("child");
	EXPECT_EQ(child.path(), "$.settings.child");
	const auto children = reader.childArray("children");
	ASSERT_EQ(children.size(), 2u);
	EXPECT_EQ(children[0].path(), "$.settings.children[0]");
	EXPECT_EQ(children[1].path(), "$.settings.children[1]");
}

TEST(JSONReaderTest, ForbidUnknownAcceptsExactAllowedSet)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["name"] = "Sparkle";
	document["count"] = 2;
	const spk::JSON::Reader reader(document, "config.json");
	EXPECT_NO_THROW(reader.forbidUnknown({"name", "count"}));
}

TEST(JSONReaderTest, MissingRequiredMemberReportsExactFailingPath)
{
	const spk::JSON::Value document = makeDocument();
	const spk::JSON::Reader reader(document, "config.json", "$.root");

	try
	{
		(void)reader.require<int>("missing");
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("config.json:$.root.missing:"), std::string::npos);
	}
}

TEST(JSONReaderTest, WrongScalarContainerAndCustomTypesReportMemberPath)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["number"] = "wrong";
	document["vector"] = 1;
	document["freePoint"] = 1;
	document["memberPoint"] = 1;
	const spk::JSON::Reader reader(document, "config.json");

	try
	{
		(void)reader.require<int>("number");
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("config.json:$.number:"), std::string::npos);
	}

	try
	{
		(void)reader.require<std::vector<int>>("vector");
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("config.json:$.vector:"), std::string::npos);
	}

	try
	{
		(void)reader.require<json_reader_test::FreePoint>("freePoint");
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("config.json:$.freePoint:"), std::string::npos);
	}

	try
	{
		(void)reader.require<json_reader_test::MemberPoint>("memberPoint");
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("config.json:$.memberPoint:"), std::string::npos);
	}
}

TEST(JSONReaderTest, FixedArrayWrongArityReportsExactMemberPath)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["fixed"] = spk::JSON::Value::array();
	document["fixed"].pushBack(1);
	const spk::JSON::Reader reader(document, "config.json", "$.root");

	try
	{
		(void)reader.require<std::array<int, 2>>("fixed");
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("config.json:$.root.fixed:"), std::string::npos);
		EXPECT_NE(std::string(error.what()).find("expected exactly 2 elements"), std::string::npos);
	}
}

TEST(JSONReaderTest, UnknownEnumListsKnownValuesAndReportsExactPath)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["mode"] = "borderless";
	const spk::JSON::Reader reader(document, "config.json");
	const std::map<std::string, Mode> modes = {
		{"fullscreen", Mode::Fullscreen},
		{"windowed", Mode::Windowed}};

	try
	{
		(void)reader.requireEnum<Mode>("mode", modes);
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("config.json:$.mode:"), std::string::npos);
		EXPECT_NE(std::string(error.what()).find("borderless"), std::string::npos);
		EXPECT_NE(std::string(error.what()).find("fullscreen"), std::string::npos);
		EXPECT_NE(std::string(error.what()).find("windowed"), std::string::npos);
	}
}

TEST(JSONReaderTest, ChildWithWrongShapeReportsChildPath)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["child"] = 12;
	const spk::JSON::Reader reader(document, "config.json");

	try
	{
		(void)reader.child("child");
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("config.json:$.child:"), std::string::npos);
	}
}

TEST(JSONReaderTest, ChildArraySupportsArbitraryElementTypesWithIndexedPaths)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["children"] = spk::JSON::Value::array();
	document["children"].pushBack(12);
	spk::JSON::Value nested = spk::JSON::Value::array();
	nested.pushBack(1.0f);
	nested.pushBack(2.0f);
	nested.pushBack(3.0f);
	document["children"].pushBack(std::move(nested));
	const spk::JSON::Reader reader(document, "config.json", "$.root");

	const auto children = reader.childArray("children");
	ASSERT_EQ(children.size(), 2u);
	EXPECT_EQ(children[0].path(), "$.root.children[0]");
	EXPECT_EQ(children[0].value().as<int>(), 12);
	EXPECT_EQ(children[1].path(), "$.root.children[1]");
	const auto &values = children[1].value().asArray();
	ASSERT_EQ(values.size(), 3u);
	EXPECT_FLOAT_EQ(values[0].as<float>(), 1.0f);
	EXPECT_FLOAT_EQ(values[1].as<float>(), 2.0f);
	EXPECT_FLOAT_EQ(values[2].as<float>(), 3.0f);
}

TEST(JSONReaderTest, ObjectOperationsOnScalarThrowJsonError)
{
	const spk::JSON::Value scalar(42);
	const spk::JSON::Reader reader(scalar, "config.json", "$.scalar");

	EXPECT_THROW((void)reader.contains("key"), spk::Exception);
	EXPECT_THROW((void)reader.optional<int>("key", 0), spk::Exception);
	EXPECT_THROW(reader.forbidUnknown({}), spk::Exception);
}

TEST(JSONReaderTest, UnknownKeyIsRejected)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["known"] = 1;
	document["unknown"] = 2;
	const spk::JSON::Reader reader(document, "config.json", "$.root");

	try
	{
		reader.forbidUnknown({"known"});
		FAIL() << "Expected spk::Exception";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("config.json:$.root.unknown:"), std::string::npos);
		EXPECT_NE(std::string(error.what()).find("unknown"), std::string::npos);
	}
}

TEST(JSONReaderTest, RequirePredicateAcceptsValidScalarsAndCustomTypes)
{
	const spk::JSON::Value document = makeDocument();
	const spk::JSON::Reader reader(document, "config.json");

	const std::string name = reader.require<std::string>(
		"name",
		[](const std::string &value) {
			return !value.empty();
		},
		"must not be empty");
	EXPECT_EQ(name, "Sparkle");

	const int maximum = 5;
	EXPECT_EQ(
		reader.require<int>(
			"count",
			[maximum](int value) {
				return value > 0 && value <= maximum;
			},
			"outside accepted range"),
		4);

	EXPECT_EQ(
		reader.require<json_reader_test::FreePoint>(
			"freePoint",
			[](const auto &point) {
				return point.x > 0 && point.y > 0;
			},
			"coordinates must be positive"),
		(json_reader_test::FreePoint{5, 6}));
}

TEST(JSONReaderTest, RequirePredicateAcceptsSequencesAndFixedArrays)
{
	const spk::JSON::Value document = makeDocument();
	const spk::JSON::Reader reader(document, "config.json");

	EXPECT_EQ(
		reader.require<std::vector<int>>(
			"numbers",
			[](const auto &numbers) {
				return numbers.size() == 3 && numbers.front() > 0;
			},
			"expected three positive integers"),
		(std::vector<int>{1, 2, 3}));

	EXPECT_EQ(
		(reader.require<std::array<int, 2>>(
			"fixed",
			[](const auto &coordinates) {
				return coordinates[0] < coordinates[1];
			},
			"invalid coordinate order")),
		(std::array<int, 2>{8, 9}));
}

TEST(JSONReaderTest, RequirePredicateFailureIncludesFilePathAndMessage)
{
	const spk::JSON::Value document = makeDocument();
	const spk::JSON::Reader reader(document, "config.json", "$.root");

	try
	{
		(void)reader.require<int>(
			"count",
			[](int value) {
				return value > 10;
			},
			"must be greater than 10");
		FAIL() << "Predicate failure should throw";
	} catch (const spk::Exception &error)
	{
		const std::string message = error.what();
		EXPECT_NE(message.find("config.json:$.root.count:"), std::string::npos);
		EXPECT_NE(message.find("must be greater than 10"), std::string::npos);
	}
}

TEST(JSONReaderTest, RequirePredicatePreservesRequiredFieldConversionFailures)
{
	spk::JSON::Value document = spk::JSON::Value::object();
	document["wrong"] = "text";
	const spk::JSON::Reader reader(document, "config.json", "$.root");
	bool invoked = false;
	const auto predicate = [&invoked](int) {
		invoked = true;
		return true;
	};

	EXPECT_THROW((void)reader.require<int>("missing", predicate, "invalid"), spk::Exception);
	EXPECT_THROW((void)reader.require<int>("wrong", predicate, "invalid"), spk::Exception);
	EXPECT_FALSE(invoked);
}

TEST(JSONReaderTest, RequirePredicateDoesNotMaskPredicateExceptions)
{
	const spk::JSON::Value document = makeDocument();
	const spk::JSON::Reader reader(document, "config.json");
	EXPECT_THROW(
		(void)reader.require<int>(
			"count",
			[](int) -> bool {
				throw std::runtime_error("predicate failure");
			},
			"invalid count"),
		std::runtime_error);
}
