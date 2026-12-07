#pragma once

#include <algorithm>
#include <bitset>
#include <cstddef>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace spk
{
	using CategoryMask = std::bitset<128>;

	// Stable process-wide names; layers, tags and collider groups use separate registries.
	// A name is assigned a single bit and is never recycled.
	class NamedMaskRegistry
	{
	private:
		mutable std::mutex _mutex;
		std::unordered_map<std::string, std::size_t> _indices;

		[[nodiscard]] std::size_t _index(const std::string &name)
		{
			auto it = _indices.find(name);
			if (it == _indices.end())
			{
				if (_indices.size() == CategoryMask{}.size())
				{
					throw std::length_error("Named mask capacity exceeded");
				}
				it = _indices.emplace(name, _indices.size()).first;
			}
			return it->second;
		}

	public:
		[[nodiscard]] CategoryMask registerName(const std::string &name)
		{
			const std::scoped_lock lock(_mutex);
			return CategoryMask{}.set(_index(name));
		}

		[[nodiscard]] CategoryMask registerNames(const std::vector<std::string> &names)
		{
			const std::scoped_lock lock(_mutex);
			// Reject capacity overflow before reserving any new bit.
			std::size_t missing = 0;
			for (auto it = names.begin(); it != names.end(); ++it)
			{
				if (!_indices.contains(*it) && std::find(names.begin(), it, *it) == it)
				{
					++missing;
				}
			}
			if (missing > CategoryMask{}.size() - _indices.size())
			{
				throw std::length_error("Named mask capacity exceeded");
			}
			CategoryMask result;
			for (const auto &name : names)
			{
				result.set(_index(name));
			}
			return result;
		}

		// Lookup never reserves bits. Unknown names match no category.
		[[nodiscard]] CategoryMask mask(const std::string &name) const
		{
			const std::scoped_lock lock(_mutex);
			const auto it = _indices.find(name);
			return it == _indices.end() ? CategoryMask{} : CategoryMask{}.set(it->second);
		}

		[[nodiscard]] CategoryMask mask(const std::vector<std::string> &names) const
		{
			const std::scoped_lock lock(_mutex);
			CategoryMask result;
			for (const auto &name : names)
			{
				if (const auto it = _indices.find(name); it != _indices.end())
				{
					result.set(it->second);
				}
			}
			return result;
		}

		[[nodiscard]] bool contains(const std::string &name) const
		{
			const std::scoped_lock lock(_mutex);
			return _indices.contains(name);
		}

		[[nodiscard]] static NamedMaskRegistry &layers()
		{
			static NamedMaskRegistry registry;
			return registry;
		}

		[[nodiscard]] static NamedMaskRegistry &groups()
		{
			static NamedMaskRegistry registry;
			return registry;
		}

		[[nodiscard]] static NamedMaskRegistry &tags()
		{
			static NamedMaskRegistry registry;
			return registry;
		}
	};
}
