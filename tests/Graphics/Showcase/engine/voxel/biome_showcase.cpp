#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/entity3d.hpp"
#include "engine/light/directional.hpp"
#include "engine/rendering/camera_component3d.hpp"
#include "engine/rendering/command/draw_engine_view_command.hpp"
#include "engine/rendering/command/viewport_uniform_render_command.hpp"
#include "engine/rendering/engine.hpp"
#include "engine/rendering/render_snapshot.hpp"
#include "engine/rendering/shadow_map/rendering_system.hpp"
#include "engine/transform3d.hpp"
#include "engine/world/chunk_collection.hpp"
#include "engine/world/voxel/chunk_rendering_system.hpp"
#include "sparkle_test/open_gl_test_context.hpp"
#include "ui/widget/text_label.hpp"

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

	using Clock = std::chrono::steady_clock;

	double milliseconds(Clock::duration duration)
	{
		return std::chrono::duration<double, std::milli>(duration).count();
	}

	std::string decimal(double value)
	{
		std::ostringstream stream;
		stream << std::fixed << std::setprecision(3) << value;
		return stream.str();
	}

	class DebugScreen final : public spk::Widget
	{
	private:
		std::vector<std::unique_ptr<spk::TextLabel>> _labels;
		std::array<unsigned, 5> _rows{};

	public:
		DebugScreen() :
			spk::Widget("Showcase debug screen", nullptr)
		{
			setGeometry({.anchor = {0, 0}, .size = showcase::ImageSize});
			activate();
		}

		void add(unsigned column, const std::string &name, const std::string &value)
		{
			if (column >= _rows.size() || _rows[column] >= 20)
			{
				throw std::runtime_error("Showcase debug screen capacity exceeded");
			}
			auto label = std::make_unique<spk::TextLabel>(name, this);
			label->setTextSize({17, 2});
			label->setAlignment({spk::Alignment::Horizontal::Left, spk::Alignment::Vertical::Center});
			label->setText(name + ": " + value);
			label->setGeometry({.anchor = {static_cast<int>(12 + column * 384), static_cast<int>(10 + _rows[column]++ * 24)}, .size = {360, 24}});
			_labels.push_back(std::move(label));
		}

		void draw(spk::RenderContext &context)
		{
			spk::RenderSnapshot::Builder builder;
			buildRenderSnapshot(builder);
			builder.build().execute(context);
		}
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
		Clock::duration _generationTime{};
		spk::Profiler::TimeMeasurementSummaries _generationPasses;
		Clock::duration _synchronizationTime{};
		std::size_t _generatedChunks = 0;
		std::size_t _prefabVoxels = 0;
		std::size_t _occupiedVoxels = 0;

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
					const auto id = chunk->volume().idAt({localX, static_cast<std::uint32_t>(y), localZ});
					if (id != 0 && id <= showcase::Snow)
					{
						return static_cast<float>(chunkY * 16 + y + 1);
					}
				}
			}
			throw std::runtime_error("No surface under showcase camera");
		}

		bool _clearCamera(const spk::Vector3 &position) const
		{
			for (int dz = -1; dz <= 1; ++dz)
			{
				for (int dx = -1; dx <= 1; ++dx)
				{
					for (int dy = 0; dy <= 1; ++dy)
					{
						const spk::World::ChunkWorldCoordinate voxel{
							static_cast<std::int64_t>(std::floor(position.x)) + dx,
							static_cast<std::int64_t>(std::floor(position.y)) + dy,
							static_cast<std::int64_t>(std::floor(position.z)) + dz};
						const Chunk *chunk = nullptr;
						if (_chunks.tryGet(Chunk::worldToChunkCoordinate(voxel), chunk) &&
							chunk->volume().idAt(spk::Vector3UInt(Chunk::worldToLocalCoordinate(voxel))) != 0)
						{
							return false;
						}
					}
				}
			}
			return true;
		}

		spk::Vector3 _playerCamera(spk::Vector3 requested, int maximumY) const
		{
			for (int radius = 0; radius <= 10; ++radius)
			{
				for (int z = -radius; z <= radius; ++z)
				{
					for (int x = -radius; x <= radius; ++x)
					{
						if (std::max(std::abs(x), std::abs(z)) != radius)
						{
							continue;
						}
						spk::Vector3 candidate{std::floor(requested.x) + x + 0.5f, 0, std::floor(requested.z) + z + 0.5f};
						if (candidate.x < -63 || candidate.x >= 63 || candidate.z < -63 || candidate.z >= 63)
						{
							continue;
						}
						candidate.y = _surface(candidate.x, candidate.z, maximumY) + 1.65f;
						if (_clearCamera(candidate))
						{
							return candidate;
						}
					}
				}
			}
			throw std::runtime_error("No unobstructed showcase camera position");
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
						const auto start = Clock::now();
						auto chunk = generator.generate({x, y, z});
						_generationTime += Clock::now() - start;
						if (!chunk)
						{
							throw std::runtime_error("Could not generate showcase chunk");
						}

						++_generatedChunks;
						for (unsigned localZ = 0; localZ < 16; ++localZ)
						{
							for (unsigned localY = 0; localY < 16; ++localY)
							{
								for (unsigned localX = 0; localX < 16; ++localX)
								{
									const auto id = chunk->volume().idAt({localX, localY, localZ});
									_occupiedVoxels += id != 0;
									_prefabVoxels += id > showcase::Snow;
								}
							}
						}
						_chunks.addChunk({x, y, z}, std::move(*chunk));
					}
				}
			}
			_generationPasses = generator.profiler().timeMeasurementSummaries();
			const auto start = Clock::now();
			_graphics.synchronize();
			_synchronizationTime = Clock::now() - start;
			if (_prefabVoxels == 0)
			{
				throw std::runtime_error("Showcase generated no prefab voxels");
			}
		}

		void capture(View shot, int maximumY, const std::filesystem::path &path, const std::string &landscape)
		{
			if (shot.player)
			{
				shot.camera = _playerCamera(shot.camera, maximumY);
				shot.target.y += shot.camera.y;
			}
			_cameraEntity.transform().place(shot.camera);
			_cameraEntity.transform().setRotation(spk::Quaternion::lookAt(shot.camera, shot.target));
			auto &gl = sparkle_test::OpenGLTestContext::instance();
			gl.reset(showcase::ImageSize);
			::glFinish();
			const auto start = Clock::now();
			_engine.refreshRenderSnapshot();
			const auto snapshotTime = Clock::now() - start;
			const auto snapshot = _engine.latestRenderSnapshot();
			if (!snapshot)
			{
				throw std::runtime_error("Could not capture showcase render snapshot");
			}
			const auto renderStart = Clock::now();
			snapshot->execute(gl.renderContext());
			spk::ViewportUniformRenderCommand({.anchor = {0, 0}, .size = showcase::ImageSize}).execute(gl.renderContext());
			spk::DrawEngineViewCommand(_view.output(), {.anchor = {0, 0}, .size = showcase::ImageSize}).execute(gl.renderContext());

			::glFinish();
			const auto renderTime = Clock::now() - renderStart;
			const auto &stats = _graphics.lastStatistics();
			DebugScreen debug;
			debug.add(0, "Landscape", landscape);
			debug.add(0, "View", shot.name);
			debug.add(0, "Seed", std::to_string(showcase::terrain::Seed));
			debug.add(0, "Resolution", "1920 x 1080");
			debug.add(1, "Chunks", std::to_string(_generatedChunks));
			debug.add(1, "Voxel capacity", std::to_string(stats.voxels));
			debug.add(1, "Occupied voxels", std::to_string(_occupiedVoxels));
			debug.add(1, "Prefab voxels", std::to_string(_prefabVoxels));
			debug.add(2, "Scene triangles", std::to_string(stats.opaqueTriangles + stats.translucentTriangles));
			debug.add(2, "Opaque triangles", std::to_string(stats.opaqueTriangles));
			debug.add(2, "Translucent triangles", std::to_string(stats.translucentTriangles));
			debug.add(2, "Scene vertices", std::to_string(stats.opaqueVertices + stats.translucentVertices));
			debug.add(3, "Generation", decimal(milliseconds(_generationTime)) + " ms");
			debug.add(3, "Generation / chunk", decimal(milliseconds(_generationTime) / _generatedChunks) + " ms");
			for (const auto &[name, summary] : _generationPasses)
			{
				if (name == showcase::Generator::GenerationMeasurement)
				{
					debug.add(3, "Generator latency", decimal(milliseconds(summary.average)) + " ms/chunk");
				}
				else
				{
					debug.add(3, name, decimal(milliseconds(summary.total) / _generatedChunks) + " ms/chunk");
				}
			}
			debug.add(3, "Meshing", decimal(milliseconds(stats.meshingTime)) + " ms");
			debug.add(3, "Meshing / chunk", decimal(stats.millisecondsPerChunk()) + " ms");
			debug.add(3, "Graphics sync", decimal(milliseconds(_synchronizationTime)) + " ms");
			debug.add(4, "Snapshot CPU", decimal(milliseconds(snapshotTime)) + " ms");
			debug.add(4, "Render wall time", decimal(milliseconds(renderTime)) + " ms");
			debug.add(4, "Frame (no overlay)", decimal(milliseconds(snapshotTime + renderTime)) + " ms");
			debug.add(4, "Camera X", decimal(shot.camera.x));
			debug.add(4, "Camera Y", decimal(shot.camera.y));
			debug.add(4, "Camera Z", decimal(shot.camera.z));
			debug.draw(gl.renderContext());
			gl.requireNoErrors();
			gl.save(path);
			std::cout << "[Showcase] " << landscape << '/' << shot.name << " | chunks=" << _generatedChunks
					  << " | generation=" << decimal(milliseconds(_generationTime) / _generatedChunks)
					  << " ms/chunk | meshing=" << decimal(stats.millisecondsPerChunk()) << " ms/chunk"
					  << " | frame=" << decimal(milliseconds(snapshotTime + renderTime)) << " ms\n";
		}
	};

	void captureLandscape(Landscape landscape, const std::filesystem::path &directory, int maximumY, std::initializer_list<View> views)
	{
		const auto definitions = showcase::registry();
		showcase::Atlas atlas;
		showcase::DaylightSky sky;
		showcase::Generator generator(definitions, landscape);
		Scene scene(definitions, atlas, sky);
		maximumY += 2; // Reserve vertical headroom for tall prefabs.
		scene.generate(generator, maximumY);
		std::filesystem::create_directories(directory);
		for (const auto &view : views)
		{
			const auto path = directory / (std::string(view.name) + ".png");
			scene.capture(view, maximumY, path, directory.filename().string());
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
		landscape(Landscape::Canyon, "mesa_canyon", 2, {{"overview", {85, 83, 91}, {0, 20, 0}}, {"aerial", {8, 115, -25}, {0, 20, 0}}, {"ravine_pov", {0, 0, -32}, {1, 5, 5}, true}, {"rim_pov", {-28, 0, -18}, {3, -5, 10}, true}, {"deadwood_pov", {-6, 0, -30}, {4, 3, 10}, true}});
		landscape(Landscape::Peaks, "high_peaks", 3, {{"overview", {72, 65, 74}, {0, 25, 0}}, {"valley_pov", {2, 0, -57}, {0, 12, 7}, true}, {"aerial", {-25, 82, 45}, {4, 23, -10}}, {"ridge_pov", {-18, 0, 18}, {24, -1, -15}, true}, {"forest_pov", {-30, 0, 5}, {0, 6, 15}, true}, {"forest_canopy", {12, 66, 35}, {-12, 28, -10}}});
		landscape(Landscape::Plains, "rolling_plains", 0, {{"overview", {77, 56, 80}, {0, 8, 0}}, {"aerial", {10, 78, 20}, {0, 8, 0}}, {"ground_pov", {-35, 0, -28}, {10, 1, 10}, true}});
		landscape(Landscape::Sea, "sea", 0, {{"overview", {-68, 44, 70}, {0, -1, 0}}, {"aerial", {10, 80, 20}, {0, 0, 0}}, {"surface_pov", {-39, 0, -38}, {12, 0, 14}, true}});
		landscape(Landscape::Cliffs, "chalk_cliffs", 2, {{"overview", {-85, 65, 80}, {0, 16, 0}}, {"foot_pov", {-30, 0, -32}, {10, 10, 12}, true}, {"cliff_top_pov", {17, 0, 12}, {-20, -3, -8}, true}});
		landscape(Landscape::Coast, "coastal_transition", 2, {{"overview", {-83, 72, 87}, {0, 14, 0}}, {"aerial", {8, 95, 25}, {0, 10, 0}}, {"beach_pov", {-8, 0, -28}, {8, 8, 0}, true}, {"cliff_top_pov", {17, 0, 25}, {-16, -4, -10}, true}});
		landscape(Landscape::Terraces, "terraced_plateaus", 1, {{"overview", {78, 65, 79}, {0, 12, 0}}, {"aerial", {10, 95, 20}, {0, 10, 0}}, {"plateau_pov", {-28, 0, -22}, {17, 1, 10}, true}, {"terrace_detail", {0, 38, 28}, {-10, 10, -10}}});
		landscape(Landscape::Dunes, "desert_dunes", 1, {{"overview", {80, 57, 82}, {0, 9, 0}}, {"aerial", {12, 90, 25}, {0, 9, 0}}, {"ground_pov", {-36, 0, -30}, {8, 2, 8}, true}});
		landscape(Landscape::Volcano, "volcanic_crater", 3, {{"overview", {80, 83, 85}, {0, 22, 0}}, {"crater", {-5, 86, -12}, {-7, 27, 7}}, {"foothills_pov", {35, 0, -42}, {-10, 8, 8}, true}, {"rim_pov", {-14, 0, -17}, {-14, -2, -8}, true}, {"basalt_detail", {8, 0, 18}, {-14, 3, -8}, true}});
		landscape(Landscape::Mixed, "plains_to_mountains", 3, {{"overview", {-82, 80, 84}, {0, 18, 0}}, {"aerial", {2, 105, 25}, {0, 15, 0}}, {"transition_pov", {-24, 0, -16}, {25, 8, 10}, true}, {"mountain_pov", {30, 0, 22}, {-35, -1, -10}, true}, {"forest_transition", {12, 0, -18}, {35, 5, 5}, true}});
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
