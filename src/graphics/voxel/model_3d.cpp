#include "voxel/model_3d.hpp"

#include <memory>
#include <utility>

#include "graphics/mesh/vertex_layouts.hpp"
#include "lighting/system.hpp"
#include "rendering/command/camera_uniform_render_command.hpp"
#include "rendering/command/draw_voxel_command.hpp"
#include "voxel/renderer.hpp"

namespace spk::Voxel
{
	namespace
	{
		std::optional<MeshBuffer> layoutFor(const Geometry::SurfaceMesh &mesh)
		{
			if (mesh.empty())
			{
				return {};
			}
			MeshBuffer layout(MeshVertexLayout::voxel());
			layout.vertexBuffer().bind(mesh.vertexBuffer());
			layout.indexBuffer().bind(mesh.indexBuffer());
			return layout;
		}
	}

	Model3DElement::Model3DElement(std::string name, Geometry geometry, spk::Palette palette) :
		Element(std::move(name)),
		_geometry(std::move(geometry)),
		_palette(std::move(palette))
	{
	}

	const Geometry &Model3DElement::geometry() const noexcept
	{
		return _geometry;
	}

	const spk::Palette &Model3DElement::palette() const noexcept
	{
		return _palette;
	}

	Model3DGraphics::Model3DGraphics(const ElementType &element) :
		_geometry(element.geometry()),
		_palette(element.palette()),
		_materialRemap(Renderer::resolveMaterialRemap(_geometry, _palette)),
		_opaqueLayout(layoutFor(_geometry.opaqueMesh())),
		_transparentLayout(layoutFor(_geometry.transparentMesh()))
	{
	}

	void Model3DGraphics::buildRenderSnapshot(RenderSnapshot::Builder &builder, const Matrix4x4 &world, const EngineView::CaptureContext &context) const
	{
		if (!_opaqueLayout && !_transparentLayout)
		{
			return;
		}
		const Light::Selection emptySelection;
		const auto &selection = context.lightSelection ? *context.lightSelection : emptySelection;
		const auto lighting = std::make_shared<const Lighting::System>(selection, context.ambientRGB, context.lightChannel, context.captureOrdinal);
		const auto camera = std::make_shared<const CameraUniformRenderCommand>(context.cameraSnapshot);
		if (_opaqueLayout)
		{
			builder.renderPass(EngineView::OpaquePassKey).emplace<DrawVoxelCommand>(_geometry, _palette, _materialRemap, world, lighting, camera, DrawVoxelCommand::Mode::Opaque, *_opaqueLayout);
		}
		if (_transparentLayout)
		{
			builder.renderPass(EngineView::WBOITPassKey).emplace<DrawVoxelCommand>(_geometry, _palette, _materialRemap, world, lighting, camera, DrawVoxelCommand::Mode::Translucent, *_transparentLayout);
		}
	}
}
