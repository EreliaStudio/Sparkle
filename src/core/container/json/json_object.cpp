#include "core/container/json/object.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace spk::JSON
{
	Value::Value(std::nullptr_t)
	{
		set(nullptr);
	}

	Value::Value(bool value)
	{
		set(value);
	}

	Value::Value(const char *value)
	{
		set(value);
	}

	Value::Value(std::string value)
	{
		set(std::move(value));
	}

	Value::Value(std::string_view value)
	{
		set(value);
	}

	Value Value::null()
	{
		return Value(nullptr);
	}

	Value Value::object()
	{
		Value result;
		result.resetToObject();
		return result;
	}

	Value Value::array()
	{
		Value result;
		result.resetToArray();
		return result;
	}

	void Value::reset()
	{
		_storage = nullptr;
	}

	Value::Type Value::type() const
	{
		switch (_storage.index())
		{
		case 0:
			return Type::Null;
		case 1:
			return Type::Boolean;
		case 2:
			return Type::Integer;
		case 3:
			return Type::Floating;
		case 4:
			return Type::String;
		case 5:
			return Type::Object;
		case 6:
			return Type::Array;
		default:
			throw std::runtime_error("Invalid JSON storage state");
		}
	}

	bool Value::isNull() const
	{
		return std::holds_alternative<std::nullptr_t>(_storage);
	}

	bool Value::isBoolean() const
	{
		return std::holds_alternative<bool>(_storage);
	}

	bool Value::isInteger() const
	{
		return std::holds_alternative<std::int64_t>(_storage);
	}

	bool Value::isFloating() const
	{
		return std::holds_alternative<double>(_storage);
	}

	bool Value::isNumber() const
	{
		return isInteger() || isFloating();
	}

	bool Value::isString() const
	{
		return std::holds_alternative<std::string>(_storage);
	}

	bool Value::isObject() const
	{
		return std::holds_alternative<Members>(_storage);
	}

	bool Value::isArray() const
	{
		return std::holds_alternative<Array>(_storage);
	}

	void Value::resetToNull()
	{
		_storage = nullptr;
	}

	void Value::resetToObject()
	{
		_storage = Members{};
	}

	void Value::resetToArray()
	{
		_storage = Array{};
	}

	Value::Members &Value::asObject()
	{
		if (Members *members = std::get_if<Members>(&_storage))
		{
			return *members;
		}
		throw std::runtime_error("JSON value is not an object");
	}

	const Value::Members &Value::asObject() const
	{
		if (const Members *members = std::get_if<Members>(&_storage))
		{
			return *members;
		}
		throw std::runtime_error("JSON value is not an object");
	}

	Value::Array &Value::asArray()
	{
		if (Array *array = std::get_if<Array>(&_storage))
		{
			return *array;
		}
		throw std::runtime_error("JSON value is not an array");
	}

	const Value::Array &Value::asArray() const
	{
		if (const Array *array = std::get_if<Array>(&_storage))
		{
			return *array;
		}
		throw std::runtime_error("JSON value is not an array");
	}

	bool Value::contains(std::string_view key) const
	{
		const Members &members = asObject();
		return members.find(key) != members.end();
	}

	std::size_t Value::count(std::string_view key) const
	{
		return contains(key) ? 1u : 0u;
	}

	Value *Value::find(std::string_view key)
	{
		Members &members = asObject();
		auto it = members.find(key);
		return it == members.end() ? nullptr : &it->second;
	}

	const Value *Value::find(std::string_view key) const
	{
		const Members &members = asObject();
		auto it = members.find(key);
		return it == members.end() ? nullptr : &it->second;
	}

	Value &Value::at(std::string_view key)
	{
		if (Value *value = find(key))
		{
			return *value;
		}
		throw std::runtime_error("Missing JSON object member: " + std::string(key));
	}

	const Value &Value::at(std::string_view key) const
	{
		if (const Value *value = find(key))
		{
			return *value;
		}
		throw std::runtime_error("Missing JSON object member: " + std::string(key));
	}

	Value &Value::at(std::size_t index)
	{
		Array &array = asArray();
		if (index >= array.size())
		{
			throw std::runtime_error("JSON array index is out of range");
		}
		return array[index];
	}

	const Value &Value::at(std::size_t index) const
	{
		const Array &array = asArray();
		if (index >= array.size())
		{
			throw std::runtime_error("JSON array index is out of range");
		}
		return array[index];
	}

	Value &Value::operator[](std::string_view key)
	{
		if (isNull())
		{
			resetToObject();
		}
		return asObject()[std::string(key)];
	}

	const Value &Value::operator[](std::string_view key) const
	{
		return at(key);
	}

	Value &Value::operator[](std::size_t index)
	{
		return at(index);
	}

	const Value &Value::operator[](std::size_t index) const
	{
		return at(index);
	}

	Value &Value::append()
	{
		if (isNull())
		{
			resetToArray();
		}
		Array &array = asArray();
		array.emplace_back();
		return array.back();
	}

	Value &Value::pushBack(Value value)
	{
		if (isNull())
		{
			resetToArray();
		}
		Array &array = asArray();
		array.push_back(std::move(value));
		return array.back();
	}

	void Value::resize(std::size_t size)
	{
		if (isNull())
		{
			resetToArray();
		}
		asArray().resize(size);
	}

	std::size_t Value::size() const
	{
		if (const Members *members = std::get_if<Members>(&_storage))
		{
			return members->size();
		}
		if (const Array *array = std::get_if<Array>(&_storage))
		{
			return array->size();
		}
		throw std::runtime_error("Only JSON object and array values have a size");
	}

	bool Value::empty() const
	{
		return size() == 0;
	}

	Value &Value::operator=(std::nullptr_t)
	{
		set(nullptr);
		return *this;
	}

	Value &Value::operator=(bool value)
	{
		set(value);
		return *this;
	}

	Value &Value::operator=(const char *value)
	{
		set(value);
		return *this;
	}

	Value &Value::operator=(std::string value)
	{
		set(std::move(value));
		return *this;
	}

	Value &Value::operator=(std::string_view value)
	{
		set(value);
		return *this;
	}

	void Value::set(std::nullptr_t)
	{
		_storage = nullptr;
	}

	void Value::set(bool value)
	{
		_storage = value;
	}

	void Value::set(const char *value)
	{
		if (value == nullptr)
		{
			set(nullptr);
			return;
		}
		_storage = std::string(value);
	}

	void Value::set(std::string value)
	{
		_storage = std::move(value);
	}

	void Value::set(std::string_view value)
	{
		_storage = std::string(value);
	}

	namespace
	{
		class Parser
		{
		private:
			std::string_view _source;
			ParseOptions _options;
			std::size_t _index = 0;

		public:
			explicit Parser(std::string_view source, const ParseOptions &options) :
				_source(source),
				_options(options)
			{
				constexpr std::string_view utf8Bom = "\xEF\xBB\xBF";
				if (_source.starts_with(utf8Bom))
				{
					if (!_options.allowUtf8Bom)
					{
						error("UTF-8 BOM is not allowed");
					}
					_source.remove_prefix(utf8Bom.size());
				}
			}

			Value parse()
			{
				skipWhitespaces();
				Value result = parseValue(0);
				skipWhitespaces();
				if (!isAtEnd())
				{
					error("Unexpected trailing characters after JSON root");
				}
				return result;
			}

		private:
			[[noreturn]] void error(std::string_view message) const
			{
				std::ostringstream stream;
				stream << message << " at line " << line() << ", column " << column();
				throw std::runtime_error(stream.str());
			}

			bool isAtEnd() const
			{
				return _index >= _source.size();
			}

			char peek() const
			{
				if (isAtEnd())
				{
					error("Unexpected end of JSON input");
				}
				return _source[_index];
			}

			char consume()
			{
				char result = peek();
				++_index;
				return result;
			}

			bool consumeIf(char expected)
			{
				if (!isAtEnd() && _source[_index] == expected)
				{
					++_index;
					return true;
				}
				return false;
			}

			void expect(char expected, std::string_view message)
			{
				if (!consumeIf(expected))
				{
					error(message);
				}
			}

			void skipWhitespaces()
			{
				while (!isAtEnd())
				{
					switch (_source[_index])
					{
					case ' ':
					case '\t':
					case '\n':
					case '\r':
						++_index;
						break;
					default:
						return;
					}
				}
			}

			std::size_t line() const
			{
				std::size_t result = 1;
				for (std::size_t i = 0; i < _index && i < _source.size(); ++i)
				{
					if (_source[i] == '\n')
					{
						++result;
					}
				}
				return result;
			}

			std::size_t column() const
			{
				std::size_t result = 1;
				for (std::size_t i = _index; i > 0; --i)
				{
					if (_source[i - 1] == '\n')
					{
						break;
					}
					++result;
				}
				return result;
			}

			Value parseValue(std::size_t depth)
			{
				if (depth > _options.maxDepth)
				{
					error("Maximum JSON nesting depth exceeded");
				}
				skipWhitespaces();
				if (isAtEnd())
				{
					error("Unexpected end of JSON input");
				}

				switch (peek())
				{
				case 'n':
					parseLiteral("null");
					return Value(nullptr);
				case 't':
					parseLiteral("true");
					return Value(true);
				case 'f':
					parseLiteral("false");
					return Value(false);
				case '"':
					return Value(parseString());
				case '{':
					return parseObject(depth);
				case '[':
					return parseArray(depth);
				case '-':
				case '0':
				case '1':
				case '2':
				case '3':
				case '4':
				case '5':
				case '6':
				case '7':
				case '8':
				case '9':
					return parseNumber();
				default:
					error("Unexpected character while parsing JSON value");
				}
			}

			void parseLiteral(std::string_view literal)
			{
				for (char expected : literal)
				{
					if (consume() != expected)
					{
						error("Invalid JSON literal");
					}
				}
			}

			Value parseObject(std::size_t depth)
			{
				Value result = Value::object();
				expect('{', "Expected '{'");
				skipWhitespaces();
				if (consumeIf('}'))
				{
					return result;
				}

				while (true)
				{
					skipWhitespaces();
					if (peek() != '"')
					{
						error("Expected string object key");
					}

					std::string key = parseString();
					skipWhitespaces();
					expect(':', "Expected ':' after object key");
					Value value = parseValue(depth + 1);

					auto &members = result.asObject();
					auto existing = members.find(key);
					if (existing != members.end())
					{
						if (_options.rejectDuplicateKeys)
						{
							error("Duplicate JSON object key");
						}
						existing->second = std::move(value);
					}
					else
					{
						members.emplace(std::move(key), std::move(value));
					}

					skipWhitespaces();
					if (consumeIf('}'))
					{
						return result;
					}
					expect(',', "Expected ',' or '}' after object member");
				}
			}

			Value parseArray(std::size_t depth)
			{
				Value result = Value::array();
				expect('[', "Expected '['");
				skipWhitespaces();
				if (consumeIf(']'))
				{
					return result;
				}

				while (true)
				{
					result.pushBack(parseValue(depth + 1));
					skipWhitespaces();
					if (consumeIf(']'))
					{
						return result;
					}
					expect(',', "Expected ',' or ']' after array value");
				}
			}

			std::string parseString()
			{
				expect('"', "Expected string opening quote");

				std::string result;
				while (!isAtEnd())
				{
					char current = consume();
					if (current == '"')
					{
						return result;
					}
					if (current == '\\')
					{
						result += parseEscapeSequence();
						continue;
					}
					const auto byte = static_cast<unsigned char>(current);
					if (byte < 0x20)
					{
						error("Control characters are not allowed in JSON strings");
					}
					if (byte < 0x80)
					{
						result += current;
						continue;
					}
					appendUtf8Sequence(result, byte);
				}

				error("Unterminated JSON string");
			}

			void appendUtf8Sequence(std::string &result, unsigned char lead)
			{
				std::size_t continuationCount = 0;
				unsigned char secondMinimum = 0x80;
				unsigned char secondMaximum = 0xBF;
				if (lead >= 0xC2 && lead <= 0xDF)
				{
					continuationCount = 1;
				}
				else if (lead >= 0xE0 && lead <= 0xEF)
				{
					continuationCount = 2;
					if (lead == 0xE0)
					{
						secondMinimum = 0xA0; // Reject overlong encodings.
					}
					else if (lead == 0xED)
					{
						secondMaximum = 0x9F; // Reject UTF-16 surrogates.
					}
				}
				else if (lead >= 0xF0 && lead <= 0xF4)
				{
					continuationCount = 3;
					if (lead == 0xF0)
					{
						secondMinimum = 0x90; // Reject overlong encodings.
					}
					else if (lead == 0xF4)
					{
						secondMaximum = 0x8F; // Reject values above U+10FFFF.
					}
				}
				else
				{
					error("Invalid UTF-8 leading byte in JSON string");
				}

				result.push_back(static_cast<char>(lead));
				for (std::size_t index = 0; index < continuationCount; ++index)
				{
					if (isAtEnd())
					{
						error("Truncated UTF-8 sequence in JSON string");
					}
					const auto continuation = static_cast<unsigned char>(consume());
					const unsigned char minimum = index == 0 ? secondMinimum : 0x80;
					const unsigned char maximum = index == 0 ? secondMaximum : 0xBF;
					if (continuation < minimum || continuation > maximum)
					{
						error("Invalid UTF-8 continuation byte in JSON string");
					}
					result.push_back(static_cast<char>(continuation));
				}
			}

			std::string parseEscapeSequence()
			{
				char escaped = consume();
				switch (escaped)
				{
				case '"':
					return "\"";
				case '\\':
					return "\\";
				case '/':
					return "/";
				case 'b':
					return "\b";
				case 'f':
					return "\f";
				case 'n':
					return "\n";
				case 'r':
					return "\r";
				case 't':
					return "\t";
				case 'u':
					return parseUnicodeEscapeAsString();
				default:
					error("Invalid JSON escape sequence");
				}
			}

			static bool isHexDigit(char character)
			{
				return (character >= '0' && character <= '9') ||
					   (character >= 'a' && character <= 'f') ||
					   (character >= 'A' && character <= 'F');
			}

			static std::uint32_t hexValue(char character)
			{
				if (character >= '0' && character <= '9')
				{
					return static_cast<std::uint32_t>(character - '0');
				}
				if (character >= 'a' && character <= 'f')
				{
					return static_cast<std::uint32_t>(10 + character - 'a');
				}
				if (character >= 'A' && character <= 'F')
				{
					return static_cast<std::uint32_t>(10 + character - 'A');
				}
				return 0;
			}

			std::uint32_t parseUnicodeEscapeCodeUnit()
			{
				std::uint32_t result = 0;
				for (std::size_t i = 0; i < 4; ++i)
				{
					char c = consume();
					if (!isHexDigit(c))
					{
						error("Invalid JSON unicode escape sequence");
					}
					result = (result << 4) | hexValue(c);
				}
				return result;
			}

			std::string parseUnicodeEscapeAsString()
			{
				std::uint32_t codePoint = parseUnicodeEscapeCodeUnit();

				if (codePoint >= 0xD800 && codePoint <= 0xDBFF)
				{
					expect('\\', "Expected low surrogate unicode escape");
					expect('u', "Expected low surrogate unicode escape");

					const std::uint32_t low = parseUnicodeEscapeCodeUnit();
					if (low < 0xDC00 || low > 0xDFFF)
					{
						error("Invalid unicode surrogate pair");
					}

					codePoint = 0x10000 + ((codePoint - 0xD800) << 10) + (low - 0xDC00);
				}
				else if (codePoint >= 0xDC00 && codePoint <= 0xDFFF)
				{
					error("Unexpected low unicode surrogate");
				}

				return codePointToString(codePoint);
			}

			static std::string codePointToString(std::uint32_t codePoint)
			{
				std::string result;
				if (codePoint <= 0x7F)
				{
					result.push_back(static_cast<char>(codePoint));
				}
				else if (codePoint <= 0x7FF)
				{
					result.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
					result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
				}
				else if (codePoint <= 0xFFFF)
				{
					result.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
					result.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
					result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
				}
				else
				{
					result.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
					result.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
					result.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
					result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
				}

				return result;
			}

			Value parseNumber()
			{
				const std::size_t start = _index;

				consumeIf('-');

				if (consumeIf('0'))
				{
					if (!isAtEnd() && peek() >= '0' && peek() <= '9')
					{
						error("Leading zeroes are not allowed in JSON numbers");
					}
				}
				else
				{
					consumeDigits("Expected digit in JSON number");
				}

				bool isFloating = false;

				if (consumeIf('.'))
				{
					isFloating = true;
					consumeDigits("Expected digit after decimal point");
				}

				if (!isAtEnd() && (peek() == 'e' || peek() == 'E'))
				{
					isFloating = true;
					consume();
					if (!isAtEnd() && (peek() == '+' || peek() == '-'))
					{
						consume();
					}
					consumeDigits("Expected digit in exponent");
				}

				const std::string number(_source.substr(start, _index - start));

				if (isFloating)
				{
					double value = 0.0;
					const auto [end, parseError] = std::from_chars(
						number.data(), number.data() + number.size(), value, std::chars_format::general);
					if (parseError != std::errc{} || end != number.data() + number.size() || !std::isfinite(value))
					{
						error("Invalid floating JSON number");
					}
					return Value(value);
				}

				std::int64_t value = 0;
				const auto [end, parseError] = std::from_chars(number.data(), number.data() + number.size(), value);
				if (parseError != std::errc{} || end != number.data() + number.size())
				{
					error("Invalid integer JSON number");
				}
				return Value(value);
			}

			void consumeDigits(std::string_view errorMessage)
			{
				if (isAtEnd() || peek() < '0' || peek() > '9')
				{
					error(errorMessage);
				}
				while (!isAtEnd() && peek() >= '0' && peek() <= '9')
				{
					consume();
				}
			}
		};

		static std::string escapeString(std::string_view value)
		{
			std::ostringstream stream;
			stream << '"';

			for (char c : value)
			{
				switch (c)
				{
				case '"':
					stream << "\\\"";
					break;
				case '\\':
					stream << "\\\\";
					break;
				case '\b':
					stream << "\\b";
					break;
				case '\f':
					stream << "\\f";
					break;
				case '\n':
					stream << "\\n";
					break;
				case '\r':
					stream << "\\r";
					break;
				case '\t':
					stream << "\\t";
					break;
				default:
					if (c >= 0 && c < 0x20)
					{
						stream << "\\u" << std::uppercase << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c)
							   << std::nouppercase << std::dec << std::setfill(' ');
					}
					else
					{
						stream << c;
					}
					break;
				}
			}

			stream << '"';
			return stream.str();
		}

		class Writer
		{
		private:
			std::ostream &_stream;
			FormatOptions _options;

		public:
			Writer(std::ostream &stream, const FormatOptions &options) :
				_stream(stream),
				_options(options)
			{
			}

			void write(const Value &value)
			{
				writeValue(value, 0);
			}

		private:
			void writeDouble(double value)
			{
				if (!std::isfinite(value))
				{
					throw std::runtime_error("JSON floating value must be finite");
				}

				std::array<char, 128> buffer{};
				const auto [end, error] = std::to_chars(
					buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::general);
				if (error != std::errc{})
				{
					throw std::runtime_error("Unable to serialize JSON floating value");
				}
				_stream.write(buffer.data(), static_cast<std::streamsize>(end - buffer.data()));
			}

			void writeIndent(std::size_t depth)
			{
				if (!_options.pretty)
				{
					return;
				}
				for (std::size_t i = 0; i < depth * _options.indentationSize; ++i)
				{
					_stream << ' ';
				}
			}

			void writeNewLine()
			{
				if (_options.pretty)
				{
					_stream << '\n';
				}
			}

			void writeValue(const Value &value, std::size_t depth)
			{
				switch (value.type())
				{
				case Value::Type::Null:
					_stream << "null";
					break;
				case Value::Type::Boolean:
					_stream << (value.as<bool>() ? "true" : "false");
					break;
				case Value::Type::Integer:
					_stream << value.as<std::int64_t>();
					break;
				case Value::Type::Floating:
					writeDouble(value.as<double>());
					break;
				case Value::Type::String:
					_stream << escapeString(value.as<std::string>());
					break;
				case Value::Type::Object:
					writeObject(value.asObject(), depth);
					break;
				case Value::Type::Array:
					writeArray(value.asArray(), depth);
					break;
				}
			}

			void writeObject(const Value::Members &members, std::size_t depth)
			{
				_stream << '{';
				if (members.empty())
				{
					_stream << '}';
					return;
				}

				writeNewLine();

				std::size_t index = 0;
				for (const auto &[key, value] : members)
				{
					writeIndent(depth + 1);
					_stream << escapeString(key) << (_options.pretty ? ": " : ":");
					writeValue(value, depth + 1);
					if (++index != members.size())
					{
						_stream << ',';
					}
					writeNewLine();
				}

				writeIndent(depth);
				_stream << '}';
			}

			void writeArray(const Value::Array &array, std::size_t depth)
			{
				_stream << '[';
				if (array.empty())
				{
					_stream << ']';
					return;
				}

				writeNewLine();

				for (std::size_t i = 0; i < array.size(); ++i)
				{
					writeIndent(depth + 1);
					writeValue(array[i], depth + 1);
					if (i + 1 != array.size())
					{
						_stream << ',';
					}
					writeNewLine();
				}

				writeIndent(depth);
				_stream << ']';
			}
		};
	}

	Value Value::fromString(std::string_view content, const ParseOptions &options)
	{
		return Parser(content, options).parse();
	}

	Value Value::loadFromFile(const std::filesystem::path &path, const ParseOptions &options)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file)
		{
			throw std::runtime_error("Unable to open JSON file: " + path.string());
		}

		std::ostringstream stream;
		stream << file.rdbuf();
		if (!file.good() && !file.eof())
		{
			throw std::runtime_error("Unable to read JSON file: " + path.string());
		}
		return fromString(stream.str(), options);
	}

	void Value::saveToFile(const std::filesystem::path &path, const FormatOptions &options) const
	{
		std::ofstream file(path, std::ios::binary);
		if (!file)
		{
			throw std::runtime_error("Unable to open JSON file for writing: " + path.string());
		}
		write(file, options);
		if (!file)
		{
			throw std::runtime_error("Unable to write JSON file: " + path.string());
		}
	}

	std::string Value::toString(const FormatOptions &options) const
	{
		std::ostringstream stream;
		write(stream, options);
		return stream.str();
	}

	void Value::write(std::ostream &stream, const FormatOptions &options) const
	{
		Writer(stream, options).write(*this);
	}

	std::ostream &operator<<(std::ostream &stream, const Value &value)
	{
		value.write(stream);
		return stream;
	}
}
