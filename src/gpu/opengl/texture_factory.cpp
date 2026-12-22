#include "gpu/opengl/texture.hpp"

#include <exception>
#include <filesystem>

#include "core/base/exception.hpp"
#include "core/container/json/reader.hpp"
#include "gpu/resources/image.hpp"

namespace spk::Asset
{
	spk::Texture Factory<spk::Texture>::create(Manager &, const std::string &, const JSON::Value &config)
	{
		JSON::Reader reader(config, {}, "Texture.config");
		reader.forbidUnknown({"path"});
		const std::string path = reader.require<std::string>(
			"path",
			[](const std::string &value) {
				return !value.empty();
			},
			"expected non-empty path");
		try
		{
			return spk::Image::open(std::filesystem::path(path));
		} catch (...)
		{
			throw spk::Exception("Texture asset: failed to load image '" + path + "'", std::current_exception());
		}
	}
}
