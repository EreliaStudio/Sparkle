#include "engine/backend/command/execute_engine_view_command.hpp"

#include <GL/glew.h>

#include <stdexcept>
#include <utility>

#include "gpu/rendering/render_context.hpp"
#include "gpu/rendering/command/render_to_framebuffer_command.hpp"

namespace spk
{
	ExecuteEngineViewCommand::ExecuteEngineViewCommand(
		std::shared_ptr<const RenderSnapshot> snapshot,
		std::shared_ptr<EngineView::Output> publisher,
		std::shared_ptr<EngineView::Output::Targets> targets,
		Texture::Handle finalTexture,
		const Camera3D &camera,
		std::shared_ptr<Light::Channel> lightChannel,
		std::shared_ptr<const Light::Selection> lightSelection,
		std::shared_ptr<ShadowMap::ResultCollection> shadowResultCollection) :
		_snapshot(std::move(snapshot)),
		_publisher(std::move(publisher)),
		_targets(std::move(targets)),
		_finalTexture(std::move(finalTexture)),
		_camera(camera),
		_lightChannel(std::move(lightChannel)),
		_lightSelection(std::move(lightSelection)),
		_shadowResultCollection(std::move(shadowResultCollection))
	{
		if (!_snapshot || !_publisher || !_targets || !_finalTexture || !_lightChannel || !_lightSelection)
		{
			throw std::invalid_argument("ExecuteEngineViewCommand requires a captured view and targets");
		}
	}

	void ExecuteEngineViewCommand::execute(RenderContext &context) const
	{
		if (context.targetSurface == nullptr || context.targetSurface->lifeCycle() != WindowLifeCycle::Ready)
		{
			_snapshot->execute(context);
			return;
		}
		_camera.execute(context);
		RenderToFramebufferCommand(_targets->opaque, _snapshot).execute(context);
		if (glGetError() != GL_NO_ERROR)
		{
			throw std::runtime_error("EngineView rendering failed before publishing its final image");
		}
		_publisher->publish(*context.targetSurface, _finalTexture);
	}
}
