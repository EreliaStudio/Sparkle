#include "gpu/opengl/texture.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

#include <cstring>
#include <limits>
#include <stdexcept>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include "core/base/exception.hpp"
#include "gpu/resources/image.hpp"
#include "gpu/rendering/render_context.hpp"

namespace spk
{
	class Texture::Instance final : public GPUResource::Instance
	{
	public:
		GLuint identifier = 0;
		GLenum target = 0;
		Vector2UInt size{0, 0};
		GLint internalFormat = GL_NONE;

		Instance()
		{
			glGenTextures(1, &identifier);
			if (identifier == 0)
			{
				throw std::runtime_error("Failed to create OpenGL texture");
			}
		}

		~Instance() override
		{
			if (identifier != 0)
			{
				glDeleteTextures(1, &identifier);
			}
		}
	};

	const Texture::Section Texture::Section::whole({0.0f, 0.0f}, {1.0f, 1.0f});

	Texture::Section::Section() :
		anchor(0.0f, 0.0f),
		size(0.0f, 0.0f)
	{
	}

	Texture::Section::Section(Vector2 anchor, Vector2 size) :
		anchor(anchor),
		size(size)
	{
	}

	Texture::Section Texture::Section::fromPixels(
		Vector2UInt textureSize, Vector2UInt pixelAnchor, Vector2UInt pixelSize)
	{
		if (textureSize.x == 0 || textureSize.y == 0 || pixelSize.x == 0 || pixelSize.y == 0)
		{
			throw std::invalid_argument("Texture pixel section dimensions must be nonzero");
		}
		if (pixelAnchor.x > textureSize.x || pixelSize.x > textureSize.x - pixelAnchor.x ||
			pixelAnchor.y > textureSize.y || pixelSize.y > textureSize.y - pixelAnchor.y)
		{
			throw std::out_of_range("Texture pixel section exceeds texture dimensions");
		}

		// A one-texel section still needs a positive normalized size. Keep
		// its interpolation entirely inside that texel.
		return {
			{(static_cast<float>(pixelAnchor.x) + 0.5f) / static_cast<float>(textureSize.x),
			 (static_cast<float>(pixelAnchor.y) + 0.5f) / static_cast<float>(textureSize.y)},
			{std::max(0.25f, static_cast<float>(pixelSize.x) - 1.0f) / static_cast<float>(textureSize.x),
			 std::max(0.25f, static_cast<float>(pixelSize.y) - 1.0f) / static_cast<float>(textureSize.y)}};
	}

	bool Texture::Section::operator==(const Section &other) const noexcept
	{
		return anchor == other.anchor && size == other.size;
	}

	bool Texture::Section::operator!=(const Section &other) const noexcept
	{
		return (*this == other) == false;
	}

	GPUResource::Kind Texture::State::_kind() const noexcept
	{
		return GPUResource::Kind::Texture;
	}

	GPUResource::RecyclingScore Texture::State::_recyclingScore(const GPUResource::Instance &base) const noexcept
	{
		const auto &instance = static_cast<const Instance &>(base);
		const GLenum target = _openGLTarget(_textureTarget);

		if (instance.target != target)
		{
			return 0;
		}

		const TextureFormat descriptor = formatDescriptor(_format);
		if (instance.size == _size && instance.internalFormat == descriptor.internalFormat)
		{
			return 2;
		}

		return 1;
	}

	GLenum Texture::_openGLTarget(Target target) noexcept
	{
		switch (target)
		{
		case Target::Texture1D:
			return GL_TEXTURE_1D;
		case Target::Texture2D:
			return GL_TEXTURE_2D;
		case Target::Texture3D:
			return GL_TEXTURE_3D;
		case Target::TextureCubeMap:
			return GL_TEXTURE_CUBE_MAP;
		}
		return GL_TEXTURE_2D;
	}

	std::size_t Texture::_bytesPerPixel(Format format)
	{
		switch (format)
		{
		case Format::GreyLevel:
			return 1;
		case Format::DualChannel:
			return 2;
		case Format::RGB:
		case Format::BGR:
			return 3;
		case Format::RGBA:
		case Format::BGRA:
		case Format::SRGB8_ALPHA8:
			return 4;
		case Format::RGBA16F:
		case Format::Depth24:
		case Format::Depth32F:
		case Format::Depth24Stencil8:
		case Format::Error:
			break;
		}

		throw std::invalid_argument("Texture format cannot contain CPU pixel data");
	}

	std::size_t Texture::_checkedByteCount(const Vector2UInt &size, Format format)
	{
		const std::size_t width = static_cast<std::size_t>(size.x);
		const std::size_t height = static_cast<std::size_t>(size.y);
		const std::size_t bytesPerPixel = _bytesPerPixel(format);

		if (width != 0 && height > std::numeric_limits<std::size_t>::max() / width)
		{
			throw std::overflow_error("Texture size overflow");
		}

		const std::size_t pixelCount = width * height;
		if (pixelCount != 0 && bytesPerPixel > std::numeric_limits<std::size_t>::max() / pixelCount)
		{
			throw std::overflow_error("Texture size overflow");
		}

		return pixelCount * bytesPerPixel;
	}

	void Texture::_bindToUnit(std::size_t bindingPoint, RenderContext &context) const
	{
		glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(bindingPoint));
		activate(context);
	}

	void Texture::_allocateRenderAttachment(const Vector2UInt &size, Format format)
	{
		const auto target = state<State>()._textureTarget;
		if (target != Target::Texture2D && target != Target::TextureCubeMap)
		{
			throw Exception("Render targets require a Texture2D or TextureCubeMap");
		}
		if (size.x == 0 || size.y == 0 || size.x > std::numeric_limits<GLsizei>::max() ||
			size.y > std::numeric_limits<GLsizei>::max())
		{
			throw Exception("Render target dimensions must be nonzero and representable by OpenGL");
		}
		if (target == Target::TextureCubeMap && size.x != size.y)
		{
			throw Exception("Render target cubemap requires square faces");
		}
		if (!isColorFormat(format) && !isDepthFormat(format) && !isDepthStencilFormat(format))
		{
			throw Exception("Unsupported render target format");
		}

		_detachResolutions();
		auto &content = state<State>();
		content._pixels.clear();
		content._size = size;
		content._format = format;
		content._contentSource = ContentSource::RenderAttachment;
		content._mipmap = Mipmap::Disable;
	}

	Texture::Texture(Target target) :
		GPUResource(std::shared_ptr<GPUResource::State>(new State(target)))
	{
	}

	Texture Texture::_createRenderAttachment(Target target, const Vector2UInt &size, Format format)
	{
		Texture result(target);
		result._allocateRenderAttachment(size, format);
		result.validate();
		return result;
	}

	void Texture::setPixels(const std::uint8_t *data, const Vector2UInt &size, Format format)
	{
		_detachResolutions();
		auto &content = state<State>();
		if (content._textureTarget != Target::Texture2D)
		{
			throw std::logic_error("CPU pixel storage currently supports Texture2D only");
		}
		if (isColorFormat(format) == false)
		{
			throw std::invalid_argument("Depth formats cannot contain CPU pixel data");
		}

		const std::size_t byteCount = _checkedByteCount(size, format);
		content._pixels.resize(byteCount);

		if (data == nullptr)
		{
			std::fill(content._pixels.begin(), content._pixels.end(), 0);
		}
		else
		{
			std::memcpy(content._pixels.data(), data, byteCount);
		}

		content._size = size;
		content._format = format;
		content._contentSource = ContentSource::PixelData;
	}

	void Texture::setPixels(std::span<const std::uint8_t> data, const Vector2UInt &size, Format format)
	{
		const std::size_t expectedSize = _checkedByteCount(size, format);
		if (data.size() != expectedSize)
		{
			throw std::invalid_argument("Texture pixel data size does not match dimensions and format");
		}

		setPixels(data.data(), size, format);
	}

	void Texture::resizePixels(const Vector2UInt &size)
	{
		_detachResolutions();
		auto &content = state<State>();
		if (content._contentSource != ContentSource::PixelData)
		{
			throw std::logic_error("Cannot resize CPU pixels of a render-target Texture");
		}
		if (content._format == Format::Error)
		{
			throw std::logic_error("Cannot resize a Texture without a configured format");
		}

		const std::size_t bytesPerPixel = _bytesPerPixel(content._format);
		std::vector<std::uint8_t> result(_checkedByteCount(size, content._format), 0);
		const std::size_t copyWidth = std::min<std::size_t>(content._size.x, size.x);
		const std::size_t copyHeight = std::min<std::size_t>(content._size.y, size.y);

		for (std::size_t y = 0; y < copyHeight; ++y)
		{
			const std::size_t sourceOffset = y * static_cast<std::size_t>(content._size.x) * bytesPerPixel;
			const std::size_t destinationOffset = y * static_cast<std::size_t>(size.x) * bytesPerPixel;
			std::memcpy(result.data() + destinationOffset, content._pixels.data() + sourceOffset, copyWidth * bytesPerPixel);
		}

		content._pixels.swap(result);
		content._size = size;
	}

	void Texture::writePixels(const std::uint8_t *data, const Vector2UInt &position, const Vector2UInt &size)
	{
		_detachResolutions();
		auto &content = state<State>();
		if (content._contentSource != ContentSource::PixelData)
		{
			throw std::logic_error("Cannot write CPU pixels into a render-target Texture");
		}
		if (data == nullptr && size.x != 0 && size.y != 0)
		{
			throw std::invalid_argument("Texture pixel source cannot be null");
		}
		if (position.x > content._size.x || size.x > content._size.x - position.x ||
			position.y > content._size.y || size.y > content._size.y - position.y)
		{
			throw std::out_of_range("Texture pixel write exceeds texture bounds");
		}

		const std::size_t bytesPerPixel = _bytesPerPixel(content._format);
		for (std::size_t y = 0; y < static_cast<std::size_t>(size.y); ++y)
		{
			const std::size_t sourceOffset = y * static_cast<std::size_t>(size.x) * bytesPerPixel;
			const std::size_t destinationPixel =
				static_cast<std::size_t>(position.x) +
				(static_cast<std::size_t>(position.y) + y) * static_cast<std::size_t>(content._size.x);

			std::memcpy(
				content._pixels.data() + destinationPixel * bytesPerPixel,
				data + sourceOffset,
				static_cast<std::size_t>(size.x) * bytesPerPixel);
		}
	}

	void Texture::setMipmap(Mipmap mipmap) noexcept
	{
		auto &content = state<State>();
		if (content._mipmap == mipmap)
		{
			return;
		}

		content._mipmap = mipmap;
	}

	std::unique_ptr<GPUResource::Instance> Texture::State::_create(RenderContext &) const
	{
		return std::make_unique<Instance>();
	}

	void Texture::State::_synchronize(GPUResource::Instance &base, RenderContext &) const
	{
		if (_size.x == 0 || _size.y == 0 || _format == Format::Error)
		{
			throw Exception("Cannot synchronize an empty Texture");
		}
		const auto descriptor = formatDescriptor(_format);
		const auto target = _openGLTarget(_textureTarget);
		if (descriptor.internalFormat == GL_NONE ||
			(_textureTarget != Target::Texture2D && _textureTarget != Target::TextureCubeMap) ||
			(_textureTarget == Target::TextureCubeMap && _contentSource != ContentSource::RenderAttachment))
		{
			throw Exception("Unsupported Texture target or format during GPU synchronization");
		}
		auto &instance = static_cast<Instance &>(base);
		if (instance.target != 0 && instance.target != target)
		{
			throw Exception("Texture received an incompatible GPU instance");
		}
		GLint maximum = 0;
		glGetIntegerv(target == GL_TEXTURE_CUBE_MAP ? GL_MAX_CUBE_MAP_TEXTURE_SIZE : GL_MAX_TEXTURE_SIZE, &maximum);
		if (_size.x > static_cast<unsigned int>(std::max(0, maximum)) ||
			_size.y > static_cast<unsigned int>(std::max(0, maximum)))
		{
			throw Exception("Texture dimensions exceed this surface's OpenGL size limit");
		}
		if (_contentSource == ContentSource::RenderAttachment)
		{
			GLint supported = GL_NONE;
			glGetInternalformativ(target, descriptor.internalFormat, GL_FRAMEBUFFER_RENDERABLE, 1, &supported);
			if (supported == GL_NONE || glGetError() != GL_NO_ERROR)
			{
				throw Exception("Texture render-target internal format is unsupported on this surface");
			}
		}

		glBindTexture(target, instance.identifier);
		const bool matches = instance.target == target && instance.size == _size &&
							 instance.internalFormat == descriptor.internalFormat;
		GLint alignment = 0;
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

		const void *pixels = _contentSource == ContentSource::PixelData && !_pixels.empty() ? _pixels.data() : nullptr;
		if (target == GL_TEXTURE_CUBE_MAP)
		{
			if (!matches)
			{
				for (GLenum face = 0; face < 6; ++face)
				{
					glTexImage2D(
						GL_TEXTURE_CUBE_MAP_POSITIVE_X + face,
						0,
						descriptor.internalFormat,
						static_cast<GLsizei>(_size.x),
						static_cast<GLsizei>(_size.y),
						0,
						descriptor.externalFormat,
						descriptor.elementType,
						nullptr);
				}
			}
		}
		else if (matches && pixels != nullptr)
		{
			glTexSubImage2D(
				target,
				0,
				0,
				0,
				static_cast<GLsizei>(_size.x),
				static_cast<GLsizei>(_size.y),
				descriptor.externalFormat,
				descriptor.elementType,
				pixels);
		}
		else if (!matches)
		{
			glTexImage2D(
				target,
				0,
				descriptor.internalFormat,
				static_cast<GLsizei>(_size.x),
				static_cast<GLsizei>(_size.y),
				0,
				descriptor.externalFormat,
				descriptor.elementType,
				pixels);
		}
		glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
		glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
		glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		if (target == GL_TEXTURE_CUBE_MAP)
		{
			glTexParameteri(target, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
		}
		if (_mipmap == Mipmap::Enable && _contentSource == ContentSource::PixelData)
		{
			glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(std::bit_width(std::max(_size.x, _size.y)) - 1));
			glGenerateMipmap(target);
		}
		else
		{
			glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, 0);
		}
		if (glGetError() != GL_NO_ERROR)
		{
			throw Exception("OpenGL failed to allocate or synchronize Texture storage");
		}
		instance.size = _size;
		instance.internalFormat = descriptor.internalFormat;
		instance.target = target;
	}

	void Texture::State::_bind(GPUResource::Instance &base, RenderContext &) const
	{
		auto &instance = static_cast<Instance &>(base);
		glBindTexture(_openGLTarget(_textureTarget), instance.identifier);
	}

	TextureFormat Texture::formatDescriptor(Format format) noexcept
	{
		switch (format)
		{
		case Format::RGB:
			return {GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, false, false};
		case Format::RGBA:
			return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, false, false};
		case Format::BGR:
			return {GL_RGB8, GL_BGR, GL_UNSIGNED_BYTE, false, false};
		case Format::BGRA:
			return {GL_RGBA8, GL_BGRA, GL_UNSIGNED_BYTE, false, false};
		case Format::GreyLevel:
			return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, false, false};
		case Format::DualChannel:
			return {GL_RG8, GL_RG, GL_UNSIGNED_BYTE, false, false};
		case Format::RGBA16F:
			return {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, false, false};
		case Format::SRGB8_ALPHA8:
			return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, false, false};
		case Format::Depth24:
			return {GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, true, false};
		case Format::Depth32F:
			return {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, true, false};
		case Format::Depth24Stencil8:
			return {GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, true, true};
		case Format::Error:
			return {};
		}
		return {};
	}

	bool Texture::isColorFormat(Format format) noexcept
	{
		switch (format)
		{
		case Format::RGB:
		case Format::RGBA:
		case Format::BGR:
		case Format::BGRA:
		case Format::GreyLevel:
		case Format::DualChannel:
		case Format::RGBA16F:
		case Format::SRGB8_ALPHA8:
			return true;
		default:
			return false;
		}
	}

	bool Texture::isDepthFormat(Format format) noexcept
	{
		return format == Format::Depth24 || format == Format::Depth32F;
	}

	bool Texture::isDepthStencilFormat(Format format) noexcept
	{
		return format == Format::Depth24Stencil8;
	}

	Texture::Target Texture::target() const noexcept
	{
		return state<State>()._textureTarget;
	}

	const Vector2UInt &Texture::size() const noexcept
	{
		return state<State>()._size;
	}

	Texture::Format Texture::format() const noexcept
	{
		return state<State>()._format;
	}

	Texture::ContentSource Texture::contentSource() const noexcept
	{
		return state<State>()._contentSource;
	}

	bool Texture::isRenderAttachment() const noexcept
	{
		return state<State>()._contentSource == ContentSource::RenderAttachment;
	}

	Texture::Mipmap Texture::mipmap() const noexcept
	{
		return state<State>()._mipmap;
	}

	const std::vector<std::uint8_t> &Texture::pixels() const
	{
		const auto &content = state<State>();
		if (content._contentSource == ContentSource::RenderAttachment)
		{
			throw std::logic_error("Render-target textures do not expose CPU pixel data");
		}

		return content._pixels;
	}

	Texture::Texture(Handle handle, std::shared_ptr<ResolutionSet> resolutions) :
		GPUResource(handle),
		_resolutions(std::move(resolutions))
	{
	}

	void Texture::_cloneResolutions(Handle previous)
	{
		if (!_resolutions)
		{
			return;
		}
		_resolutions = std::make_shared<ResolutionSet>(*_resolutions);
		for (auto &level : _resolutions->levels)
		{
			if (level.identifier() == previous.identifier())
			{
				level = handle();
			}
		}
	}

	void Texture::_detachResolutions()
	{
		if (_resolutions)
		{
			_setState(_cloneState());
			_resolutions.reset();
		}
	}

	Texture Texture::resolution(const ResolutionPredicate &predicate) const
	{
		if (!predicate)
		{
			throw Exception("Texture resolution predicate cannot be empty");
		}
		Texture result(*this);
		bool found = false;
		const auto consider = [&](const Texture &candidate) {
			if (predicate(candidate) && (!found || candidate.size().x > result.size().x))
			{
				result = candidate;
				found = true;
			}
		};
		if (_resolutions)
		{
			for (const auto &level : _resolutions->levels)
			{
				consider(Texture(level, _resolutions));
			}
		}
		else
		{
			consider(*this);
		}
		return result;
	}

	Texture Texture::resolution(const Vector2UInt &available) const
	{
		return resolution([&](const Texture &candidate) {
			return candidate.size().x <= available.x && candidate.size().y <= available.y;
		});
	}

	void Texture::_validateResolution(const Texture &texture) const
	{
		const auto base = size(), candidate = texture.size();
		if (target() != Target::Texture2D || texture.target() != Target::Texture2D ||
			isRenderAttachment() || texture.isRenderAttachment() || !isColorFormat(format()) || format() != texture.format() ||
			base.x == 0 || base.y == 0 || candidate.x == 0 || candidate.y == 0 ||
			std::uint64_t(base.x) * candidate.y != std::uint64_t(base.y) * candidate.x)
		{
			throw Exception("Texture resolution must be a CPU color texture with matching format and aspect ratio");
		}
		if (base == candidate)
		{
			throw Exception("Texture resolution already exists");
		}
		if (_resolutions)
		{
			for (const auto &level : _resolutions->levels)
			{
				if (level->size() == candidate)
				{
					throw Exception("Texture resolution already exists");
				}
			}
		}
	}

	void Texture::addResolution(const Texture &texture)
	{
		_validateResolution(texture);
		Texture copy;
		copy.setPixels(texture.pixels(), texture.size(), texture.format());
		copy.setMipmap(texture.mipmap());
		copy.validate();
		if (!_resolutions)
		{
			auto resolutions = std::make_shared<ResolutionSet>();
			resolutions->levels = {handle(), copy.handle()};
			_resolutions = std::move(resolutions);
		}
		else
		{
			_resolutions->levels.push_back(copy.handle());
		}
	}

	void Texture::addResolution(const std::filesystem::path &path)
	{
		addResolution(Image::open(path));
	}

	void Texture::addResolution(std::span<const std::uint8_t> encodedData)
	{
		addResolution(Image(encodedData));
	}

	Texture::Resolution Texture::resolve(const Section &section, const Vector2UInt &available) const
	{
		if (!_resolutions)
		{
			return {handle(), available};
		}
		Vector2UInt selectedSize = available;
		unsigned int bestWidth = 0;
		const auto selected = resolution([&](const Texture &candidate) {
			const double width = std::round(std::abs(double(section.size.x)) * candidate.size().x);
			const double height = std::round(std::abs(double(section.size.y)) * candidate.size().y);
			if (!std::isfinite(width) || !std::isfinite(height) || width < 1 || height < 1 || width > available.x || height > available.y)
			{
				return false;
			}
			if (candidate.size().x > bestWidth)
			{
				bestWidth = candidate.size().x;
				selectedSize = {static_cast<unsigned int>(width), static_cast<unsigned int>(height)};
			}
			return true;
		});
		return {selected.handle(), selectedSize};
	}

	void Texture::saveAsPng(const std::filesystem::path &path) const
	{
		const auto &content = state<State>();
		if (content._contentSource == ContentSource::RenderAttachment || isColorFormat(content._format) == false)
		{
			throw std::logic_error("Only CPU color textures can be exported as PNG files");
		}
		if (content._pixels.empty() || content._size.x == 0 || content._size.y == 0)
		{
			throw std::logic_error("Cannot save an empty Texture");
		}

		const int channels = static_cast<int>(_bytesPerPixel(content._format));
		const std::uint8_t *data = content._pixels.data();
		std::vector<std::uint8_t> converted;

		if (content._format == Format::BGR || content._format == Format::BGRA)
		{
			converted = content._pixels;
			for (std::size_t index = 0; index < converted.size(); index += static_cast<std::size_t>(channels))
			{
				std::swap(converted[index], converted[index + 2]);
			}
			data = converted.data();
		}

		if (path.has_parent_path())
		{
			std::filesystem::create_directories(path.parent_path());
		}

		const int stride = static_cast<int>(content._size.x) * channels;
		if (stbi_write_png(
				path.string().c_str(),
				static_cast<int>(content._size.x),
				static_cast<int>(content._size.y),
				channels,
				data,
				stride) == 0)
		{
			throw std::runtime_error("Failed to write PNG file: " + path.string());
		}
	}
}
