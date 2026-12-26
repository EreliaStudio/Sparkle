#include "engine/rendering/voxel/renderer.hpp"

namespace spk::Voxel
{
	Renderer::Renderer(const std::string &name, spk::Entity3D *owner) :
		RenderingComponent3D(name, owner)
	{
	}
}
