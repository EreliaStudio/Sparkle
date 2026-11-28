#pragma once

#include "container/capacity_pool.hpp"
#include "exception.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace spk
{
	class ByteStream
	{
	private:
		class Storage
		{
		private:
			static constexpr std::size_t Alignment = alignof(std::max_align_t) < 16 ? 16 : alignof(std::max_align_t);

		public:
			std::byte *const memory;
			const std::size_t capacity;
			std::size_t size = 0;

			explicit Storage(std::size_t capacity) :
				memory(static_cast<std::byte *>(::operator new(capacity, std::align_val_t{Alignment}))),
				capacity(capacity)
			{
			}

			~Storage()
			{
				::operator delete(memory, std::align_val_t{Alignment});
			}

			Storage(const Storage &) = delete;
			Storage &operator=(const Storage &) = delete;
		};

	public:
		class Writer;

		class Reader
		{
		private:
			std::shared_ptr<const Storage> _buffer;
			std::size_t _begin = 0;
			std::size_t _end = 0;
			mutable std::size_t _cursor = 0;

			friend class ByteStream;
			Reader(std::shared_ptr<const Storage> buffer, std::size_t begin, std::size_t end) :
				_buffer(std::move(buffer)),
				_begin(begin),
				_end(end)
			{
			}

		public:
			[[nodiscard]] std::size_t size() const noexcept
			{
				return _end - _begin;
			}
			[[nodiscard]] std::size_t readOffset() const noexcept
			{
				return _cursor;
			}
			[[nodiscard]] std::size_t remaining() const noexcept
			{
				return size() - _cursor;
			}
			[[nodiscard]] bool empty() const noexcept
			{
				return size() == 0;
			}
			void reset() const noexcept
			{
				_cursor = 0;
			}

			void seek(std::size_t offset) const
			{
				if (offset > size())
				{
					throw spk::Exception("ByteStream reader seek outside bounds.");
				}
				_cursor = offset;
			}

			void skip(std::size_t count) const
			{
				if (count > remaining())
				{
					throw spk::Exception("ByteStream reader skip outside bounds.");
				}
				_cursor += count;
			}

			[[nodiscard]] std::span<const std::byte> data() const noexcept
			{
				if (size() == 0)
				{
					return {};
				}
				return std::span<const std::byte>(_buffer->memory + _begin, size());
			}

			void pull(void *destination, std::size_t count) const
			{
				if (count > remaining())
				{
					throw spk::Exception("ByteStream reader read outside bounds.");
				}
				if (count != 0)
				{
					std::memcpy(destination, _buffer->memory + _begin + _cursor, count);
				}
				_cursor += count;
			}

			template <typename TValue>
				requires std::is_trivially_copyable_v<TValue>
			const Reader &operator>>(TValue &value) const
			{
				pull(&value, sizeof(TValue));
				return *this;
			}

			void readAt(std::size_t offset, void *destination, std::size_t count) const
			{
				if (offset > size() || count > size() - offset)
				{
					throw spk::Exception("ByteStream reader read outside bounds.");
				}
				subreader(offset, offset + count).pull(destination, count);
			}

			template <typename TValue>
				requires std::is_trivially_copyable_v<TValue>
			void skip() const
			{
				skip(sizeof(TValue));
			}

			template <typename TValue>
				requires std::is_trivially_copyable_v<TValue>
			[[nodiscard]] TValue get() const
			{
				std::array<std::byte, sizeof(TValue)> bytes;
				pull(bytes.data(), bytes.size());
				return std::bit_cast<TValue>(bytes);
			}

			template <typename TValue>
				requires std::is_trivially_copyable_v<TValue>
			[[nodiscard]] TValue peek() const
			{
				return readAt<TValue>(readOffset());
			}

			template <typename TValue>
				requires std::is_trivially_copyable_v<TValue>
			[[nodiscard]] TValue readAt(std::size_t offset) const
			{
				std::array<std::byte, sizeof(TValue)> bytes;
				readAt(offset, bytes.data(), bytes.size());
				return std::bit_cast<TValue>(bytes);
			}

			const Reader &operator>>(std::string &value) const
			{
				std::uint32_t length = 0;
				*this >> length;
				if (length > remaining())
				{
					throw spk::Exception("ByteStream string exceeds reader bounds.");
				}
				std::string decoded(length, '\0');
				pull(decoded.data(), length);
				value = std::move(decoded);
				return *this;
			}

			[[nodiscard]] Reader subreader(std::size_t begin, std::size_t end) const
			{
				if (begin > end || end > size())
				{
					throw spk::Exception("Invalid nested ByteStream reader bounds.");
				}
				return Reader(_buffer, _begin + begin, _begin + end);
			}
		};


		class Writer
		{
		private:
			std::shared_ptr<Storage> _buffer;
			bool _consumed = false;

			void _check() const
			{
				if (_consumed)
				{
					throw spk::Exception("ByteStream writer has been consumed.");
				}
			}

			[[nodiscard]] static std::shared_ptr<Storage> _acquire(std::size_t capacity)
			{
				static CapacityPool<Storage> pool([](std::size_t count) {
					return new Storage(count);
				});
				auto lease = pool.obtain(capacity, [](Storage &storage) {
					storage.size = 0;
				});
				auto owner = std::make_shared<CapacityPool<Storage>::Lease>(std::move(lease));
				return std::shared_ptr<Storage>(owner, owner->get());
			}

			void _ensureCapacity(std::size_t capacity)
			{
				if (capacity <= (_buffer ? _buffer->capacity : 0))
				{
					return;
				}
				auto replacement = _acquire(capacity);
				if (_buffer && _buffer->size != 0)
				{
					std::memcpy(replacement->memory, _buffer->memory, _buffer->size);
					replacement->size = _buffer->size;
				}
				_buffer = std::move(replacement);
			}

		public:
			enum class Initialization
			{
				Zero,
				Uninitialized
			};

			Writer() = default;
			explicit Writer(std::size_t capacity)
			{
				reserve(capacity);
			}
			explicit Writer(const ByteStream &stream);
			explicit Writer(ByteStream &&stream);
			Writer(const Writer &) = delete;
			Writer &operator=(const Writer &) = delete;
			Writer(Writer &&other) noexcept :
				_buffer(std::move(other._buffer)),
				_consumed(std::exchange(other._consumed, true))
			{
			}
			Writer &operator=(Writer &&other) noexcept
			{
				if (this != &other)
				{
					_buffer = std::move(other._buffer);
					_consumed = std::exchange(other._consumed, true);
				}
				return *this;
			}

			void load(const ByteStream &stream);

			void clear()
			{
				_check();
				if (_buffer)
				{
					_buffer->size = 0;
				}
			}

			[[nodiscard]] std::size_t size() const
			{
				_check();
				return _buffer ? _buffer->size : 0;
			}

			[[nodiscard]] bool empty() const
			{
				return size() == 0;
			}

			[[nodiscard]] std::size_t capacity() const
			{
				_check();
				return _buffer ? _buffer->capacity : 0;
			}

			[[nodiscard]] std::span<std::byte> data()
			{
				_check();
				return _buffer ? std::span<std::byte>(_buffer->memory, _buffer->size) : std::span<std::byte>{};
			}

			[[nodiscard]] std::span<const std::byte> data() const
			{
				_check();
				return _buffer ? std::span<const std::byte>(_buffer->memory, _buffer->size) : std::span<const std::byte>{};
			}

			void reserve(std::size_t capacity)
			{
				_check();
				_ensureCapacity(capacity);
			}

			void resize(std::size_t size, Initialization initialization = Initialization::Zero)
			{
				const auto previousSize = this->size();
				_ensureCapacity(size);
				if (_buffer)
				{
					if (size > previousSize && initialization == Initialization::Zero)
					{
						std::memset(_buffer->memory + previousSize, 0, size - previousSize);
					}
					_buffer->size = size;
				}
			}

			void append(const void *source, std::size_t count)
			{
				const auto previousSize = size();
				if (count > std::numeric_limits<std::size_t>::max() - previousSize)
				{
					throw spk::Exception("ByteStream buffer size overflow.");
				}
				if (count == 0)
				{
					return;
				}
				if (source == nullptr)
				{
					throw spk::Exception("ByteStream append requires a source.");
				}
				const auto *bytes = static_cast<const std::byte *>(source);
				const auto *first = data().data();
				const bool internal = previousSize != 0 && !std::less<>{}(bytes, first) && std::less<>{}(bytes, first + previousSize);
				const auto offset = internal ? static_cast<std::size_t>(bytes - first) : 0;
				if (internal && count > previousSize - offset)
				{
					throw spk::Exception("ByteStream append source exceeds bounds.");
				}
				resize(previousSize + count, Initialization::Uninitialized);
				std::memmove(_buffer->memory + previousSize, internal ? _buffer->memory + offset : bytes, count);
			}

			void edit(std::size_t offset, const void *source, std::size_t count)
			{
				if (offset > size() || count > size() - offset)
				{
					throw spk::Exception("ByteStream edit outside bounds.");
				}
				if (count != 0)
				{
					if (source == nullptr)
					{
						throw spk::Exception("ByteStream edit requires a source.");
					}
					std::memmove(_buffer->memory + offset, source, count);
				}
			}

			template <typename TValue>
				requires std::is_trivially_copyable_v<TValue>
			Writer &operator<<(const TValue &value)
			{
				append(&value, sizeof(TValue));
				return *this;
			}

			Writer &operator<<(std::string_view value)
			{
				if (value.size() > std::numeric_limits<std::uint32_t>::max())
				{
					throw spk::Exception("ByteStream string exceeds maximum length.");
				}
				*this << static_cast<std::uint32_t>(value.size());
				append(value.data(), value.size());
				return *this;
			}

			Writer &operator<<(const std::string &value)
			{
				return *this << std::string_view(value);
			}

			// Transitional forwarding methods for existing serialization consumers.
			void push(const void *source, std::size_t count)
			{
				append(source, count);
			}

			template <typename TValue>
				requires std::is_trivially_copyable_v<TValue>
			void append(const TValue &value)
			{
				append(&value, sizeof(TValue));
			}

			template <typename TValue>
				requires std::is_trivially_copyable_v<TValue>
			void push(const TValue &value)
			{
				append(value);
			}

			template <typename TValue>
				requires std::is_trivially_copyable_v<TValue>
			void edit(std::size_t offset, const TValue &value)
			{
				edit(offset, &value, sizeof(TValue));
			}

			[[nodiscard]] std::span<std::byte> writableData()
			{
				return data();
			}

			[[nodiscard]] ByteStream build() &&
			{
				_check();
				_consumed = true;
				return ByteStream(std::move(_buffer));
			}
		};

	private:
		std::shared_ptr<const Storage> _buffer;

		explicit ByteStream(std::shared_ptr<const Storage> buffer) :
			_buffer(std::move(buffer))
		{
		}

	public:
		ByteStream() = default;

		[[nodiscard]] std::size_t size() const noexcept
		{
			return _buffer ? _buffer->size : 0;
		}

		[[nodiscard]] bool empty() const noexcept
		{
			return size() == 0;
		}

		[[nodiscard]] std::span<const std::byte> data() const noexcept
		{
			return _buffer ? std::span<const std::byte>(_buffer->memory, _buffer->size) : std::span<const std::byte>{};
		}

		[[nodiscard]] Reader reader(std::size_t begin, std::size_t end) const
		{
			if (begin > end || end > size())
			{
				throw spk::Exception("Invalid ByteStream reader bounds.");
			}
			return Reader(_buffer, begin, end);
		}

		[[nodiscard]] Reader reader() const
		{
			return reader(0, size());
		}
	};
}

namespace spk
{
	inline ByteStream::Writer::Writer(const ByteStream &stream)
	{
		load(stream);
	}

	inline ByteStream::Writer::Writer(ByteStream &&stream)
	{
		if (stream._buffer && stream._buffer.use_count() == 1)
		{
			_buffer = std::const_pointer_cast<Storage>(std::move(stream._buffer));
			return;
		}
		load(stream);
		stream._buffer.reset();
	}

	inline void ByteStream::Writer::load(const ByteStream &stream)
	{
		resize(stream.size(), Initialization::Uninitialized);
		if (!stream.empty())
		{
			std::memcpy(data().data(), stream.data().data(), stream.size());
		}
	}
}
