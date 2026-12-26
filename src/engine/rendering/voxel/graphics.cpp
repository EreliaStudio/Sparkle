#include "engine/rendering/voxel/graphics.hpp"

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/base/exception.hpp"

namespace spk::MeshVertexLayout
{
	using Type = VertexLayout::Attribute::Type;

	const VertexLayout &voxel()
	{
		static const auto layout = [] {
			VertexLayout result;
			result.addAttribute(0, Type::Float, 3);
			result.addAttribute(1, Type::Float, 3);
			result.addAttribute(2, Type::Float, 2);
			result.addAttribute(3, Type::UnsignedInt, 1, VertexLayout::Interpretation::Integer);
			if (result.stride() != sizeof(Voxel::Geometry::Vertex))
			{
				throw std::logic_error("Vertex layout stride does not match the mesh vertex type");
			}
			return result;
		}();
		return layout;
	}
}

namespace spk::Voxel
{
	void Graphics::_validate(const Geometry &geometry, const spk::Palette &palette)
	{
		std::string missing;
		spk::GPUResource::Identifier atlas = 0;
		for (const auto &slot : geometry.materialSlots())
		{
			const auto *material = palette.find(slot.name);
			if (material == nullptr)
			{
				if (!missing.empty())
				{
					missing += ", ";
				}
				missing += slot.name;
				continue;
			}
			const auto *albedo = material->find("albedo");
			if (albedo == nullptr || !albedo->texture)
			{
				throw spk::Exception("Voxel Renderer: slot '" + slot.name + "' has no valid albedo");
			}
			const auto id = albedo->texture.identifier();
			if (atlas != 0 && atlas != id)
			{
				throw spk::Exception("Voxel Renderer: incompatible albedo atlases");
			}
			atlas = id;
		}
		if (!missing.empty())
		{
			throw spk::Exception("Voxel Renderer: missing material slots: " + missing);
		}
	}

	std::vector<std::uint32_t> Graphics::_resolveRemap(const Geometry &geometry, const spk::Palette &palette)
	{
		_validate(geometry, palette);
		std::vector<std::uint32_t> remap(geometry.materialSlots().size());
		std::uint32_t paletteIndex = 0;
		for (const auto &[name, material] : palette.materials())
		{
			(void)material;
			const auto found = geometry.materialIndices().find(name);
			if (found != geometry.materialIndices().end())
			{
				remap[found->second] = paletteIndex;
			}
			if (paletteIndex == std::numeric_limits<std::uint32_t>::max())
			{
				throw spk::Exception("Voxel Renderer: too many palette materials");
			}
			++paletteIndex;
		}
		return remap;
	}

	MeshBuffer Graphics::createLayout(const Geometry::SurfaceMesh &mesh)
	{
		MeshBuffer layout(MeshVertexLayout::voxel());
		if (!mesh.empty())
		{
			layout.vertexBuffer().bind(mesh.vertexBuffer());
			layout.indexBuffer().bind(mesh.indexBuffer());
		}
		return layout;
	}

	void Graphics::bind(Geometry geometry)
	{
		std::vector<std::uint32_t> remap;
		if (_palette)
		{
			remap = _resolveRemap(geometry, *_palette);
		}
		const auto createLayout = [](const Geometry::SurfaceMesh &mesh) -> std::optional<MeshBuffer> {
			if (mesh.empty())
			{
				return {};
			}
			return Graphics::createLayout(mesh);
		};
		auto opaque = createLayout(geometry.opaqueMesh());
		auto translucent = createLayout(geometry.transparentMesh());
		_geometry = std::move(geometry);
		_opaqueLayout = std::move(opaque);
		_translucentLayout = std::move(translucent);
		_materialRemap = std::move(remap);
	}

	void Graphics::bind(spk::Palette palette)
	{
		std::vector<std::uint32_t> remap;
		if (_geometry)
		{
			remap = _resolveRemap(*_geometry, palette);
		}
		_palette = std::move(palette);
		_materialRemap = std::move(remap);
	}

	void Graphics::clearGeometry() noexcept
	{
		_geometry.reset();
		_opaqueLayout.reset();
		_translucentLayout.reset();
		_materialRemap.clear();
	}

	void Graphics::clearPalette() noexcept
	{
		_palette.reset();
		_materialRemap.clear();
	}

	const Geometry *Graphics::geometry() const noexcept
	{
		return _geometry ? &*_geometry : nullptr;
	}

	const MeshBuffer *Graphics::opaqueLayout() const noexcept
	{
		return _opaqueLayout ? &*_opaqueLayout : nullptr;
	}

	const MeshBuffer *Graphics::translucentLayout() const noexcept
	{
		return _translucentLayout ? &*_translucentLayout : nullptr;
	}

	const spk::Palette *Graphics::palette() const noexcept
	{
		return _palette ? &*_palette : nullptr;
	}

	const std::vector<std::uint32_t> &Graphics::materialRemap() const noexcept
	{
		return _materialRemap;
	}
}
