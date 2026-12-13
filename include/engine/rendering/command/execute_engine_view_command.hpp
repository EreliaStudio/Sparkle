#pragma once

#include <memory>

#include "engine/rendering/command/camera_uniform_render_command.hpp"
#include "engine/rendering/engine_view.hpp"
#include "engine/rendering/render_command.hpp"
#include "engine/rendering/render_snapshot.hpp"
#include "graphics/opengl/framebuffer.hpp"

namespace spk
{
	class ExecuteEngineViewCommand final : public RenderCommand
	{
	private:
		std::shared_ptr<const RenderSnapshot> _snapshot;
		std::shared_ptr<EngineView::Output> _publisher;
		std::shared_ptr<EngineView::Output::Targets> _targets;
		Texture::Handle _finalTexture;
		CameraUniformRenderCommand _camera;
		std::shared_ptr<Light::Channel> _lightChannel;
		std::shared_ptr<const Light::Selection> _lightSelection;

	public:
		ExecuteEngineViewCommand(
			std::shared_ptr<const RenderSnapshot> snapshot,
			std::shared_ptr<EngineView::Output> publisher,
			std::shared_ptr<EngineView::Output::Targets> targets,
			Texture::Handle finalTexture,
			const Camera3D &camera,
			std::shared_ptr<Light::Channel> lightChannel,
			std::shared_ptr<const Light::Selection> lightSelection);

		void execute(RenderContext &context) const override;
	};
}
