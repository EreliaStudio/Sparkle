#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "engine/registry.hpp"
#include "graphics/opengl/mesh_buffer.hpp"
#include "graphics/palette.hpp"
#include "rendering/engine/rendering_component.hpp"
#include "voxel/geometry.hpp"

namespace spk::Voxel
{
	class Renderer final : public spk::RenderingComponent3D,
						   public spk::Registry<Renderer, spk::EngineHeadless *>::Object
	{
	private:
		std::optional<Geometry> _geometry;
		std::optional<MeshBuffer> _opaqueLayout;
		std::optional<MeshBuffer> _translucentLayout;
		std::optional<spk::Palette> _palette;
		std::vector<std::uint32_t> _materialRemap;

		static void _validate(const Geometry &geometry, const spk::Palette &palette);
	public:
		[[nodiscard]] static std::vector<std::uint32_t> resolveMaterialRemap(
			const Geometry &geometry, const spk::Palette &palette);

		explicit Renderer(const std::string &name = "Voxel renderer", spk::Entity3D *owner = nullptr);

		void bind(Geometry geometry);
		void bind(spk::Palette palette);
		void clearGeometry() noexcept;
		void clearPalette() noexcept;

		[[nodiscard]] const Geometry *geometry() const noexcept;
		[[nodiscard]] const MeshBuffer *opaqueLayout() const noexcept;
		[[nodiscard]] const MeshBuffer *translucentLayout() const noexcept;
		[[nodiscard]] const spk::Palette *palette() const noexcept;
		[[nodiscard]] const std::vector<std::uint32_t> &materialRemap() const noexcept;
	};
}
