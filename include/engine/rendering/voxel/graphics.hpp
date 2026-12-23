#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "gpu/opengl/mesh_buffer.hpp"
#include "gpu/opengl/vertex_layout.hpp"
#include "gpu/resources/palette.hpp"
#include "engine/voxel/geometry.hpp"

namespace spk::MeshVertexLayout
{
	[[nodiscard]] const VertexLayout &voxel();
}

namespace spk::Voxel
{
	// Shared non-ECS render payload for chunks and articulated model parts.
	class Graphics
	{
	private:
		std::optional<Geometry> _geometry;
		std::optional<MeshBuffer> _opaqueLayout;
		std::optional<MeshBuffer> _translucentLayout;
		std::optional<spk::Palette> _palette;
		std::vector<std::uint32_t> _materialRemap;

		static void _validate(const Geometry &geometry, const spk::Palette &palette);
		[[nodiscard]] static std::vector<std::uint32_t> _resolveRemap(
			const Geometry &geometry, const spk::Palette &palette);

	public:
		[[nodiscard]] static MeshBuffer createLayout(const Geometry::SurfaceMesh &mesh);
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
