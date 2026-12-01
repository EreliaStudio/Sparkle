#pragma once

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

	// Stable process-wide names; layers and tags use separate registries.
	// A name is assigned a single bit and is never recycled.
	class NamedMaskRegistry
	{
	private:
		std::mutex _mutex;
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
		[[nodiscard]] CategoryMask mask(const std::string &name)
		{
			const std::scoped_lock lock(_mutex);
			return CategoryMask{}.set(_index(name));
		}

		[[nodiscard]] CategoryMask mask(const std::vector<std::string> &names)
		{
			const std::scoped_lock lock(_mutex);
			CategoryMask result;
			for (const auto &name : names)
			{
				result.set(_index(name));
			}
			return result;
		}

		[[nodiscard]] static NamedMaskRegistry &layers()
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
