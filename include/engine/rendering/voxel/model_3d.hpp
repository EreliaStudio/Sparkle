#pragma once

#include <optional>
#include <string>

#include "engine/rendering/model3d/object.hpp"
#include "engine/rendering/model3d/renderer.hpp"
#include "engine/rendering/voxel/graphics.hpp"
#include "engine/voxel/volume.hpp"

namespace spk::Voxel
{
	class RenderingSystem;

	// A baked voxel part, independent of the current model pose.
	class Model3DElement final : public spk::Model3D::Blueprint::Element
	{
	private:
		Geometry _geometry;
		spk::Palette _palette;

	public:
		Model3DElement(std::string name, Geometry geometry, spk::Palette palette);
		// Bake once at blueprint construction; animation never remeshes the part.
		Model3DElement(std::string name, const Volume &volume, spk::Palette palette, const Definition::Registry &definitions);
		[[nodiscard]] const Geometry &geometry() const noexcept;
		[[nodiscard]] const spk::Palette &palette() const noexcept;
	};

	// Construction facade: publishes the ordinary immutable Model3D blueprint.
	class Model3DBlueprint
	{
	public:
		class Builder;
	};

	class Model3DBlueprint::Builder
	{
	private:
		spk::Model3D::Blueprint::Builder _builder;
		std::optional<Definition::Registry> _definitions;
		std::optional<spk::Palette> _palette;
		bool _started = false;

		void _ensureConfigurable() const;
		void _ensureBound() const;

	public:
		void bind(const Definition::Registry &definitions);
		void bind(const spk::Palette &palette);

		Model3DElement &setRoot(std::string name, const Volume &volume);
		Model3DElement &attach(Model3DElement &parent, const std::string &attachment, std::string name, const Volume &volume);
		[[nodiscard]] spk::Model3D::Blueprint build();
	};

	class Model3DGraphics final : public Graphics
	{
	public:
		using ElementType = Model3DElement;
		using RenderingSystem = spk::Voxel::RenderingSystem;

		explicit Model3DGraphics(const ElementType &element);
	};

	using Model3D = spk::Model3D::Object<Model3DGraphics>;
	using Model3DRenderer = spk::Model3DRenderer<Model3DGraphics>;
}
