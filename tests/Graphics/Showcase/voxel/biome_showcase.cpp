#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"
#include "light/directional.hpp"
#include "rendering/command/draw_engine_view_command.hpp"
#include "rendering/command/viewport_uniform_render_command.hpp"
#include "rendering/engine/camera_component3d.hpp"
#include "rendering/engine/engine.hpp"
#include "rendering/render_snapshot.hpp"
#include "shadow_map/rendering_system.hpp"
#include "sparkle_test/open_gl_test_context.hpp"
#include "world/chunk_collection.hpp"
#include "world/voxel/chunk_rendering_system.hpp"

#include "biome_showcase_fixture.hpp"

namespace
{
	namespace showcase = sparkle_test::biome_showcase;
	using Chunk = showcase::terrain::Chunk;
	using Collection = spk::World::ChunkCollection<Chunk>;
	using Landscape = showcase::Landscape;

	struct View
	{
		const char *name;
		spk::Vector3 camera;
		spk::Vector3 target;
		bool player = false;
	};

	class Scene
	{
	private:
		spk::Engine _engine;
		Collection _chunks;
		spk::Entity3D _cameraEntity{"Showcase camera"};
		spk::Entity3D _sunEntity{"Showcase sun"};
		spk::Entity3D _skyEntity{"Showcase sky"};
		spk::CameraComponent3D &_camera = _cameraEntity.addComponent<spk::CameraComponent3D>();
		spk::EngineView &_view;
		spk::Light::Directional &_sun = _sunEntity.addComponent<spk::Light::Directional>();
		Chunk::RenderingSystem &_graphics;

		spk::EngineView &_createView()
		{
			_camera.setPerspective(0.95f, static_cast<float>(showcase::ImageSize.x) / showcase::ImageSize.y, 0.1f, 300.0f);
			_engine.addEntity(&_cameraEntity);
			return _engine.addView("Biome showcase", &_camera, showcase::ImageSize);
		}

		Chunk::RenderingSystem &_createGraphics()
		{
			_engine.addSystem<spk::ShadowMap::RenderingSystem>();
			return _engine.addSystem<Chunk::RenderingSystem>();
		}

		void _configureLighting()
		{
			_view.ambientLight().setColor({1.0f, 1.0f, 1.0f});
			_view.ambientLight().setIntensity(0.32f);
			_sunEntity.transform().place({-36, 75, 20});
			_sunEntity.transform().setRotation(spk::Quaternion::lookAt({-36, 75, 20}, {0, 0, 0}));
			_sun.setColor({1.0f, 0.94f, 0.79f});
			_sun.setIntensity(1.35f);
			_sun.setCastsShadows(true);
			_sun.setShadowResolution(1024);
			_sun.setShadowDistance(160.0f);
			_sun.setShadowFilter(spk::Light::ShadowFilter::PCF3x3);
			_engine.addEntity(&_sunEntity);
		}

		float _surface(float x, float z, int maximumY) const
		{
			const int chunkX = static_cast<int>(std::floor(x / 16.0f));
			const int chunkZ = static_cast<int>(std::floor(z / 16.0f));
			const auto localX = static_cast<std::uint32_t>(std::floor(x) - chunkX * 16);
			const auto localZ = static_cast<std::uint32_t>(std::floor(z) - chunkZ * 16);
			for (int chunkY = maximumY; chunkY >= -1; --chunkY)
			{
				const Chunk *chunk = nullptr;
				if (!_chunks.tryGet({chunkX, chunkY, chunkZ}, chunk))
				{
					continue;
				}
				for (int y = 15; y >= 0; --y)
				{
					if (chunk->volume().atRaw({localX, static_cast<std::uint32_t>(y), localZ}) != 0)
					{
						return static_cast<float>(chunkY * 16 + y + 1);
					}
				}
			}
			throw std::runtime_error("No surface under showcase camera");
		}

	public:
		Scene(const spk::Voxel::Definition::Registry &definitions, const showcase::Atlas &atlas, const showcase::DaylightSky &sky) :
			_view(_createView()),
			_graphics(_createGraphics())
		{
			_chunks.attach(_engine);
			_graphics.bind(_chunks, showcase::palette(atlas), definitions);
			sky.bind(_skyEntity.addComponent<spk::Skybox>());
			_engine.addEntity(&_skyEntity);
			_configureLighting();
		}

		void generate(showcase::Generator &generator, int maximumY)
		{
			for (int z = -4; z <= 3; ++z)
			{
				for (int x = -4; x <= 3; ++x)
				{
					for (int y = -1; y <= maximumY; ++y)
					{
						auto chunk = generator.generate({x, y, z});
						if (!chunk)
						{
							throw std::runtime_error("Could not generate showcase chunk");
						}
						_chunks.addChunk({x, y, z}, std::move(*chunk));
					}
				}
			}
			_graphics.synchronize();
		}

		void capture(View shot, int maximumY, const std::filesystem::path &path)
		{
			if (shot.player)
			{
				shot.camera.y = _surface(shot.camera.x, shot.camera.z, maximumY) + 1.65f;
				shot.target.y += shot.camera.y;
			}
			_cameraEntity.transform().place(shot.camera);
			_cameraEntity.transform().setRotation(spk::Quaternion::lookAt(shot.camera, shot.target));
			auto &gl = sparkle_test::OpenGLTestContext::instance();
			gl.reset(showcase::ImageSize);
			_engine.refreshRenderSnapshot();
			const auto snapshot = _engine.latestRenderSnapshot();
			if (!snapshot)
			{
				throw std::runtime_error("Could not capture showcase render snapshot");
			}
			snapshot->execute(gl.renderContext());
			spk::ViewportUniformRenderCommand({.anchor = {0, 0}, .size = showcase::ImageSize}).execute(gl.renderContext());
			spk::DrawEngineViewCommand(_view.output(), {.anchor = {0, 0}, .size = showcase::ImageSize}).execute(gl.renderContext());
			gl.requireNoErrors();
			gl.save(path);
		}
	};

	void captureLandscape(Landscape landscape, const std::filesystem::path &directory, int maximumY, std::initializer_list<View> views)
	{
		const auto definitions = showcase::registry();
		showcase::Atlas atlas;
		showcase::DaylightSky sky;
		showcase::Generator generator(definitions, landscape);
		Scene scene(definitions, atlas, sky);
		scene.generate(generator, maximumY);
		std::filesystem::create_directories(directory);
		for (const auto &view : views)
		{
			const auto path = directory / (std::string(view.name) + ".png");
			scene.capture(view, maximumY, path);
			std::cout << path.string() << '\n';
		}
	}

	void captureAll(const std::filesystem::path &output, std::string_view selection)
	{
		bool selected = false;
		const auto landscape = [&](Landscape type, const char *name, int height, std::initializer_list<View> views) {
			if (selection.empty() || selection == name)
			{
				selected = true;
				captureLandscape(type, output / name, height, views);
			}
		};
		landscape(Landscape::Canyon, "mesa_canyon", 2, {{"overview", {85, 83, 91}, {0, 20, 0}}, {"aerial", {8, 115, -25}, {0, 20, 0}}, {"ravine_pov", {0, 0, -32}, {1, 5, 5}, true}, {"rim_pov", {-19, 0, -18}, {3, -8, 10}, true}});
		landscape(Landscape::Peaks, "high_peaks", 3, {{"overview", {72, 65, 74}, {0, 25, 0}}, {"valley_pov", {2, 0, -57}, {0, 12, 7}, true}, {"aerial", {-25, 82, 45}, {4, 23, -10}}, {"ridge_pov", {-18, 0, 18}, {24, -4, -15}, true}});
		landscape(Landscape::Plains, "rolling_plains", 0, {{"overview", {77, 56, 80}, {0, 8, 0}}, {"aerial", {10, 78, 20}, {0, 8, 0}}, {"ground_pov", {-35, 0, -28}, {10, 1, 10}, true}});
		landscape(Landscape::Sea, "sea", 0, {{"overview", {-68, 44, 70}, {0, -1, 0}}, {"aerial", {10, 80, 20}, {0, 0, 0}}, {"surface_pov", {-39, 0, -38}, {12, 0, 14}, true}});
		landscape(Landscape::Cliffs, "chalk_cliffs", 2, {{"overview", {-85, 65, 80}, {0, 16, 0}}, {"foot_pov", {-30, 0, -32}, {10, 10, 12}, true}, {"cliff_top_pov", {24, 0, 12}, {-20, -8, -8}, true}});
		landscape(Landscape::Coast, "coastal_transition", 2, {{"overview", {-83, 72, 87}, {0, 14, 0}}, {"aerial", {8, 95, 25}, {0, 10, 0}}, {"beach_pov", {-8, 0, -28}, {8, 8, 0}, true}, {"cliff_top_pov", {24, 0, 25}, {-16, -10, -10}, true}});
		landscape(Landscape::Terraces, "terraced_plateaus", 1, {{"overview", {78, 65, 79}, {0, 12, 0}}, {"aerial", {10, 95, 20}, {0, 10, 0}}, {"plateau_pov", {-28, 0, -22}, {17, 3, 10}, true}});
		landscape(Landscape::Dunes, "desert_dunes", 1, {{"overview", {80, 57, 82}, {0, 9, 0}}, {"aerial", {12, 90, 25}, {0, 9, 0}}, {"ground_pov", {-36, 0, -30}, {8, 2, 8}, true}});
		landscape(Landscape::Volcano, "volcanic_crater", 3, {{"overview", {80, 83, 85}, {0, 22, 0}}, {"crater", {-5, 86, -12}, {-7, 27, 7}}, {"foothills_pov", {35, 0, -42}, {-10, 8, 8}, true}, {"rim_pov", {-14, 0, -15}, {-14, -4, -8}, true}});
		landscape(Landscape::Mixed, "plains_to_mountains", 3, {{"overview", {-82, 80, 84}, {0, 18, 0}}, {"aerial", {2, 105, 25}, {0, 15, 0}}, {"transition_pov", {-24, 0, -16}, {25, 8, 10}, true}, {"mountain_pov", {30, 0, 22}, {-35, -4, -10}, true}});
		if (!selected)
		{
			throw std::runtime_error("Unknown showcase landscape: " + std::string(selection));
		}
	}
}

int main(int argc, char **argv)
{
	try
	{
		const std::filesystem::path output = argc > 1 ? argv[1] : "showcase-images";
		const std::string_view selection = argc > 2 ? argv[2] : "";
		sparkle_test::OpenGLTestContext::instance().makeCurrent();
		captureAll(output, selection);
		return 0;
	} catch (const std::exception &error)
	{
		std::cerr << "Showcase capture failed: " << error.what() << '\n';
		return 1;
	}
}
