#include "rendering/command/draw_voxel_command.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "exception.hpp"
#include "graphics/internal/resource.hpp"
#include "graphics/mesh/vertex_layouts.hpp"
#include "graphics/opengl/state.hpp"

namespace spk
{
	Program &DrawVoxelCommand::_sharedProgram(Mode mode)
	{
		if (mode != Mode::Opaque && mode != Mode::Translucent)
		{
			throw spk::Exception("Voxel draw: invalid rendering mode");
		}
		const auto build = [](Mode variant) {
			std::string fragment(resources::text("shaders/voxel_opaque.frag.glsl"));
			if (variant == Mode::Translucent)
			{
				const auto versionEnd = fragment.find('\n');
				if (versionEnd == std::string::npos)
				{
					throw spk::Exception("Voxel draw: fragment shader is missing its GLSL version");
				}
				fragment.insert(versionEnd + 1, "#define SPK_VOXEL_TRANSLUCENT 1\n");
			}
			Program program(
				std::string(resources::text("shaders/voxel_opaque.vert.glsl")),
				std::move(fragment));
			program.bindShaderStorageBlock("Instances", InstanceBinding);
			program.bindShaderStorageBlock("Materials", MaterialBinding);
			program.bindShaderStorageBlock("MaterialRemap", MaterialRemapBinding);
			if (variant == Mode::Translucent)
			{
				program.bindShaderStorageBlock("SlotOpacities", SlotOpacityBinding);
			}
			program.bindShaderStorageBlock("ForwardLighting", Lighting::System::BindingPoint);
			program.bindShaderStorageBlock("ForwardShadows", Lighting::System::ShadowBindingPoint);
			for (std::size_t i = 0; i < Lighting::System::MaxShadowSamplers; ++i)
			{
				program.bindSampler("uShadowMaps[" + std::to_string(i) + "]", 1 + i);
			}
			for (std::size_t i = 0; i < Lighting::System::MaxPointShadowSamplers; ++i)
			{
				program.bindSampler(
					"uPointShadowMaps[" + std::to_string(i) + "]",
					Lighting::System::PointShadowBindingBase + i);
			}
			program.bindSampler("uAlbedo", AlbedoUnit);
			return program;
		};
		static Program opaque = build(Mode::Opaque);
		static Program translucent = build(Mode::Translucent);
		return mode == Mode::Translucent ? translucent : opaque;
	}

	std::vector<DrawVoxelCommand::MaterialData> DrawVoxelCommand::_resolveMaterials(
		const Palette &palette, Texture::Handle &atlas)
	{
		std::vector<MaterialData> result;
		result.reserve(palette.materials().size());
		for (const auto &[name, material] : palette.materials())
		{
			const auto *binding = material.find("albedo");
			if (binding == nullptr || !binding->texture)
			{
				throw spk::Exception("Voxel draw: missing albedo for '" + name + "'");
			}
			if (atlas && atlas.identifier() != binding->texture.identifier())
			{
				throw spk::Exception("Voxel draw: inconsistent albedo atlases");
			}
			atlas = binding->texture;
			result.push_back({binding->section.anchor, binding->section.size});
		}
		return result;
	}

	MeshBuffer DrawVoxelCommand::_buildLayout(const Voxel::Geometry &geometry, Mode mode)
	{
		MeshBuffer layout;
		const auto &mesh = mode == Mode::Opaque ? geometry.opaqueMesh() : geometry.transparentMesh();
		if (!mesh.empty())
		{
			layout.vertexBuffer().setLayout(MeshVertexLayout::voxel());
			layout.indexBuffer().setType(IndexBuffer::Type::UnsignedInt);
			layout.vertexBuffer().bind(mesh.vertexBuffer());
			layout.indexBuffer().bind(mesh.indexBuffer());
		}
		return layout;
	}

	DrawVoxelCommand::DrawVoxelCommand(
		Voxel::Geometry geometry,
		const Palette &palette,
		std::vector<std::uint32_t> materialRemap,
		Matrix4x4 model,
		std::shared_ptr<const Lighting::System> lighting,
		std::shared_ptr<const CameraUniformRenderCommand> camera,
		Mode mode) :
		DrawVoxelCommand(
			std::move(geometry), palette, std::move(materialRemap), std::vector<Matrix4x4>{model}, std::move(lighting), std::move(camera), mode)
	{
	}

	DrawVoxelCommand::DrawVoxelCommand(
		Voxel::Geometry geometry,
		const Palette &palette,
		std::vector<std::uint32_t> materialRemap,
		Matrix4x4 model,
		std::shared_ptr<const Lighting::System> lighting,
		std::shared_ptr<const CameraUniformRenderCommand> camera,
		Mode mode,
		const MeshBuffer &layout) :
		DrawVoxelCommand(
			std::move(geometry), palette, std::move(materialRemap), std::vector<Matrix4x4>{model}, std::move(lighting), std::move(camera), mode, layout)
	{
	}

	DrawVoxelCommand::DrawVoxelCommand(
		Voxel::Geometry geometry,
		const Palette &palette,
		std::vector<std::uint32_t> materialRemap,
		std::vector<Matrix4x4> models,
		std::shared_ptr<const Lighting::System> lighting,
		std::shared_ptr<const CameraUniformRenderCommand> camera,
		Mode mode) :
		DrawVoxelCommand(
			geometry, palette, std::move(materialRemap), std::move(models), std::move(lighting), std::move(camera), mode, _buildLayout(geometry, mode))
	{
	}

	DrawVoxelCommand::DrawVoxelCommand(
		Voxel::Geometry geometry,
		const Palette &palette,
		std::vector<std::uint32_t> materialRemap,
		std::vector<Matrix4x4> models,
		std::shared_ptr<const Lighting::System> lighting,
		std::shared_ptr<const CameraUniformRenderCommand> camera,
		Mode mode,
		const MeshBuffer &layout) :
		_mode(mode),
		_layout(layout),
		_program(_sharedProgram(mode)),
		_instances(InstanceBinding, 0, sizeof(Matrix4x4)),
		_materials(MaterialBinding, 0, sizeof(MaterialData)),
		_materialRemap(MaterialRemapBinding, 0, sizeof(std::uint32_t)),
		_slotOpacities(SlotOpacityBinding, 0, sizeof(float)),
		_albedo(AlbedoUnit, Sampler::Filtering::Nearest, Sampler::Wrap::ClampToEdge, Sampler::MipmapFiltering::Disabled),
		_lighting(std::move(lighting)),
		_camera(std::move(camera))
	{
		const auto &mesh = _mode == Mode::Opaque ? geometry.opaqueMesh() : geometry.transparentMesh();
		if (mesh.empty())
		{
			if (_layout.vertexBuffer().size() != 0 || _layout.indexBuffer().size() != 0)
			{
				throw spk::Exception("Voxel draw: layout does not match the empty mesh");
			}
		}
		else if (_layout.vertexBuffer().buffer() == nullptr || _layout.indexBuffer().buffer() == nullptr ||
				 _layout.vertexBuffer().buffer()->data().data() != mesh.vertexBuffer().data().data() ||
				 _layout.indexBuffer().buffer()->data().data() != mesh.indexBuffer().data().data())
		{
			throw spk::Exception("Voxel draw: layout does not match the mesh publications");
		}
		if (!_lighting)
		{
			throw spk::Exception("Voxel draw: lighting system is required");
		}
		if (models.empty())
		{
			throw spk::Exception("Voxel draw: at least one instance is required");
		}
		Texture::Handle atlas;
		const auto materials = _resolveMaterials(palette, atlas);
		if (materialRemap.size() != geometry.materialSlots().size())
		{
			throw spk::Exception("Voxel draw: material remap has an unexpected size");
		}
		for (const std::uint32_t index : materialRemap)
		{
			if (index >= materials.size())
			{
				throw spk::Exception("Voxel draw: material remap index out of range");
			}
		}
		const auto bind = [](ShaderStorageBuffer &gpu, auto values) {
			ByteStream::Writer writer(values.size_bytes());
			writer.append(values.data(), values.size_bytes());
			gpu.bind(std::move(writer).build());
		};
		bind(_materialRemap, std::span<const std::uint32_t>(materialRemap));
		if (_mode == Mode::Translucent)
		{
			std::vector<float> opacities;
			opacities.reserve(geometry.materialSlots().size());
			for (const auto &slot : geometry.materialSlots())
			{
				opacities.push_back(slot.opacity);
			}
			bind(_slotOpacities, std::span<const float>(opacities));
		}
		bind(_materials, std::span<const MaterialData>(materials));
		bind(_instances, std::span<const Matrix4x4>(models));
		if (!atlas)
		{
			throw spk::Exception("Voxel draw: no albedo atlas");
		}
		_albedo.setTexture(std::move(atlas));
		_albedo.validate();
	}

	void DrawVoxelCommand::execute(RenderContext &context) const
	{
		if (_layout.indexBuffer().count() == 0)
		{
			return;
		}
		if (_mode == Mode::Opaque)
		{
			OpenGL::State::DepthTest{}.apply(context);
			OpenGL::State::Blend::disabled(context).apply(context);
		}
		else
		{
			OpenGL::State::DepthTest{.write = false}.apply(context);
			auto blend = OpenGL::State::Blend::disabled(context);
			blend.attachments[0] = {.enabled = true, .sourceRGB = OpenGL::State::BlendFactor::One, .destinationRGB = OpenGL::State::BlendFactor::One, .sourceAlpha = OpenGL::State::BlendFactor::One, .destinationAlpha = OpenGL::State::BlendFactor::One};
			blend.attachments[1] = {.enabled = true, .sourceRGB = OpenGL::State::BlendFactor::Zero, .destinationRGB = OpenGL::State::BlendFactor::OneMinusSourceColor, .sourceAlpha = OpenGL::State::BlendFactor::Zero, .destinationAlpha = OpenGL::State::BlendFactor::OneMinusSourceColor};
			blend.apply(context);
		}
		OpenGL::State::Rasterization{}.apply(context);
		if (_camera)
		{
			_camera->execute(context);
		}
		_program.activate(context);
		_instances.activate(context);
		_materials.activate(context);
		_materialRemap.activate(context);
		if (_mode == Mode::Translucent)
		{
			_slotOpacities.activate(context);
		}
		_lighting->activate(context);
		const auto shadows = _lighting->activateShadows(context);
		_albedo.activate(context);
		_layout.activate(context);
		_program.renderInstanced(
			Program::Primitive::Triangles, IndexBuffer::Type::UnsignedInt, 0, _layout.indexBuffer().count(), _instances.dynamicElementCount());
	}
}
