#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "../../../Common/collision/shape_cast_oracles.hpp"
#include "../../../Common/collision/shape_cast_voxel_fixture.hpp"
#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/chunk_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/model_3d_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/entity3d.hpp"
#include "geometry/primitive_mesh.hpp"
#include "light/directional.hpp"
#include "primitive3d/mesh.hpp"
#include "rendering/command/draw_engine_view_command.hpp"
#include "rendering/command/viewport_uniform_render_command.hpp"
#include "rendering/engine/camera_component3d.hpp"
#include "rendering/engine/color_mesh_3d_renderer.hpp"
#include "rendering/engine/color_mesh_model_3d.hpp"
#include "rendering/engine/engine.hpp"
#include "rendering/engine/shape_cast_renderer.hpp"
#include "rendering/engine/transform_gizmo_3d.hpp"
#include "sparkle_test/gif_comparison.hpp"
#include "sparkle_test/open_gl_test_context.hpp"
#include "sparkle_test/paths.hpp"
#include "system/services.hpp"

namespace
{
	using namespace spk;
	constexpr Vector2UInt ImageSize{320, 240};
	constexpr RGB Gray{0.48f, 0.48f, 0.48f};
	constexpr int FrameCount = 24;

	int sweepStep(int frame)
	{
		return frame <= FrameCount / 2 ? frame : FrameCount - frame;
	}

	struct Body
	{
		std::unique_ptr<Entity3D> entity;
		ColorMesh3DRenderer *renderer;
	};

	class Scene
	{
	private:
		Engine _engine;
		Entity3D _observer{"shape cast observer"};
		Entity3D _preview{"shape cast preview"};
		Entity3D _light{"shape cast light"};
		std::unique_ptr<ColorMeshModel3D> _model;
		std::unique_ptr<Entity3D> _articulatedEntity;
		std::unique_ptr<Model3D::ObjectHeadless> _sourceModel;
		std::unique_ptr<Entity3D> _sourceEntity;
		std::unique_ptr<Entity3D> _probe;
		std::unique_ptr<Entity3D> _requestedEntity;
		LineRenderer3D *_requestedRenderer = nullptr;
		std::vector<Body> _bodies;
		ShapeCastRenderer &_renderer;
		EngineView *_view = nullptr;

		// The requested pose is a separate, collider-free entity. Its gizmo
		// follows the full requested rigid motion, never the resolved hit.
		LineRenderer3D &previewRequest(const Entity3D &source, const ShapeCasting::Motion &motion)
		{
			if (!_requestedEntity)
			{
				_requestedEntity = std::make_unique<Entity3D>("requested final pose");
				_requestedRenderer = &_requestedEntity->addComponent<LineRenderer3D>("requested shape");
				_requestedEntity->addComponent<TransformGizmo3D>().setRadius(1.4f);
				_engine.addEntity(_requestedEntity.get());
			}
			const auto destination = ShapeCasting::transformAt(source.transform().modelMatrix(), motion, 1);
			const Vector3 position{destination[3][0], destination[3][1], destination[3][2]};
			const auto angle = motion.rotation.length();
			const auto delta = angle == 0 ? Quaternion::identity() : Quaternion::fromAxisAngle(Vector3(motion.rotation), static_cast<float>(angle * 180 / std::numbers::pi_v<double>));
			_requestedEntity->transform().place(position);
			_requestedEntity->transform().setRotation(delta * source.transform().rotation());
			EXPECT_EQ(_requestedEntity->transform().position(), position);
			const auto &gizmoMatrix = _requestedEntity->transform().modelMatrix();
			for (std::size_t column = 0; column < 3; ++column)
			{
				for (std::size_t row = 0; row < 3; ++row)
				{
					EXPECT_NEAR(gizmoMatrix[column][row], destination[column][row], 1e-5f);
				}
			}
			return *_requestedRenderer;
		}

		void add(std::unique_ptr<Entity3D> entity, Mesh3D mesh)
		{
			auto &renderer = entity->addComponent<ColorMesh3DRenderer>();
			renderer.bind(std::move(mesh));
			renderer.setColor(Gray);
			_engine.addEntity(entity.get());
			_bodies.push_back({std::move(entity), &renderer});
		}

	public:
		explicit Scene(bool orbitLeft = true) :
			_renderer(_preview.addComponent<ShapeCastRenderer>())
		{
			auto &observer = _observer.addComponent<CameraComponent3D>();
			const Vector3 eye = orbitLeft ? Vector3{-10, 5, 5} : Vector3{5, 5, 10};
			_observer.transform().place(eye);
			_observer.transform().setRotation(Quaternion::lookAt(eye, {}));
			observer.setOrthographic(-6, 6, -4.5f, 4.5f, 0.1f, 40);
			_engine.addEntity(&_observer);
			_engine.addEntity(&_preview);
			_view = &_engine.addView("preview", &observer, ImageSize);
			_view->setBackgroundColor({0.06f, 0.09f, 0.14f});
			_view->ambientLight().setColor({1, 1, 1});
			_view->ambientLight().setIntensity(0.45f);

			const Vector3 lightPosition = orbitLeft ? Vector3{-6, 9, 3} : Vector3{3, 9, 6};
			_light.transform().place(lightPosition);
			_light.transform().setRotation(Quaternion::lookAt(lightPosition, {}));
			auto &light = _light.addComponent<Light::Directional>();
			light.setColor({1, 1, 1});
			light.setIntensity(0.85f);
			_engine.addEntity(&_light);
		}

		~Scene()
		{
			_engine.removeView("preview");
		}

		void sweepMotion(const std::string &name, Entity3D &body, const Collider &collider, const ShapeCasting::Motion &motion, std::size_t expectedHits, bool requireBoth = false);
		void angularSweep(const std::string &name, Vector3 start, Vector3 target, const ShapeCasting::Motion &motion, bool expectHit, bool requireBoth = false, Vector3 initialRotation = {});
		void sphereMotion(const std::string &name, Vector3 start, const std::vector<Vector3> &targets, const ShapeCasting::Motion &motion, std::size_t expectedHits, bool requireBoth = false);
		void capsuleMotion(const std::string &name, Vector3 target, const ShapeCasting::Motion &motion, bool expectHit, bool requireBoth = false);

		void box(Vector3 position, Vector3 size, bool rotated = false)
		{
			auto entity = std::make_unique<Entity3D>("box obstacle");
			entity->transform().place(position);
			if (rotated)
			{
				entity->transform().setEulerRotation({0, 25, 30});
				entity->transform().rescale({1, 1.4f, 0.7f});
			}
			auto &collider = entity->addComponent<BoxCollider>();
			collider.setSize(size);
			add(std::move(entity), Primitive3D::boxMesh({}, size));
		}

		void sphere(Vector3 position, float radius)
		{
			auto entity = std::make_unique<Entity3D>("sphere obstacle");
			entity->transform().place(position);
			auto &collider = entity->addComponent<SphereCollider>();
			collider.setRadius(radius);
			add(std::move(entity), Primitive3D::sphereMesh({}, radius));
		}

		void mesh()
		{
			auto entity = std::make_unique<Entity3D>("triangle wall");
			Mesh3D::Builder builder;
			const Vector3 normal{-1, 0, 0};
			builder.addShape({{0, 1, -1}, normal}, {{0, -1, -1}, normal}, {{0, -1, 1}, normal}, {{0, 1, 1}, normal});
			const auto geometry = std::move(builder).build();
			auto &collider = entity->addComponent<MeshCollider>();
			collider.bind(Geometry::Mesh::from(geometry, [](const Mesh3DVertex &vertex) {
				return vertex.position;
			}));
			add(std::move(entity), geometry);
		}

		template <typename TCollider = MeshCollider>
		void voxelGeometry(const Voxel::Geometry &geometry, Vector3 position)
		{
			auto entity = std::make_unique<Entity3D>("voxel geometry");
			entity->transform().place(position);
			auto &collider = entity->addComponent<TCollider>();
			collider.bind(geometry.depthMesh());
			Mesh3D::Builder visual;
			for (const auto &vertex : geometry.opaqueMesh().vertices())
			{
				(void)visual.addVertex({vertex.position, vertex.normal});
			}
			visual.addIndices(geometry.opaqueMesh().indices());
			add(std::move(entity), std::move(visual).build());
		}

		template <typename TCollider = MeshCollider>
		void voxelOpening()
		{
			voxelGeometry<TCollider>(sparkle_test::shape_cast::voxelOpening(), {-0.5f, -2, -0.5f});
		}

		template <typename TCollider = MeshCollider>
		void voxelStairs()
		{
			voxelGeometry<TCollider>(sparkle_test::shape_cast::voxelStairs(), {-1.5f, -1.5f, -1.5f});
		}

		void customMesh(const Geometry::Mesh &geometry)
		{
			auto entity = std::make_unique<Entity3D>("custom mesh");
			auto &collider = entity->addComponent<MeshCollider>();
			collider.bind(geometry);
			Mesh3D::Builder visual;
			const auto vertices = geometry.vertices();
			const auto indices = geometry.indices();
			for (std::size_t i = 0; i < indices.size(); i += 3)
			{
				const auto a = vertices[indices[i]], b = vertices[indices[i + 1]], c = vertices[indices[i + 2]];
				const auto cross = (b - a).cross(c - a);
				const auto length = static_cast<float>(cross.length());
				const auto normal = cross / Vector3{length, length, length};
				visual.addIndex(visual.addVertex({a, normal}));
				visual.addIndex(visual.addVertex({b, normal}));
				visual.addIndex(visual.addVertex({c, normal}));
			}
			add(std::move(entity), std::move(visual).build());
		}

		void rotatedBox(Vector3 position, Vector3 size, float angle)
		{
			auto entity = std::make_unique<Entity3D>("rotated box");
			entity->transform().place(position);
			entity->transform().setEulerRotation({0, 0, angle});
			auto &collider = entity->addComponent<BoxCollider>();
			collider.setSize(size);
			add(std::move(entity), Primitive3D::boxMesh({}, size));
		}

		void mirroredBox(Vector3 position, Vector3 size)
		{
			auto entity = std::make_unique<Entity3D>("mirrored box");
			entity->transform().place(position);
			entity->transform().rescale({-2, 0.5f, 1});
			auto &collider = entity->addComponent<BoxCollider>();
			collider.setSize(size);
			add(std::move(entity), Primitive3D::boxMesh({}, size));
		}

		void previewSeparation(const ShapeCasting::Result &result)
		{
			if (result.normal && result.penetrationDepth)
			{
				const double depth = *result.penetrationDepth;
				const auto translation = *result.normal * ShapeCasting::Point{depth, depth, depth};
				const ShapeCasting::Motion motion{.translation = translation};
				auto &requested = previewRequest(*_probe, motion);
				_renderer.bindMotion(*_probe->getComponent<BoxCollider>(), motion, result, &requested);
			}
		}

		void checkSeparatedSource(const Vector3 &position)
		{
			ASSERT_NE(_probe, nullptr);
			const auto *collider = _probe->getComponent<BoxCollider>();
			ASSERT_NE(collider, nullptr);
			const auto original = _probe->transform().position();
			const auto service = spk::services(&_engine)->shapeCast;
			_probe->transform().place(position);
			EXPECT_EQ(service->any(*collider, {}), ShapeCastAnyResult::Miss);
			_probe->transform().place(original);
			const auto restored = service->cast(*collider, {});
			EXPECT_TRUE(restored.unresolved.empty());
			ASSERT_EQ(restored.hits.size(), 1u);
			EXPECT_EQ(restored.hits.front().geometry.status, ShapeCasting::Status::InitialOverlap);
		}

		void articulated()
		{
			Model3D::Blueprint::Builder builder;
			auto &root = builder.setRoot<ColorMeshModelElement>("torso", Primitive3D::boxMesh({}, {0.5f, 2, 0.5f}), Gray);
			root.addCollisionGeometry(Geometry::Primitives::box({}, {0.5f, 2, 0.5f}));
			root.addAttachmentPoint("joint", {});
			auto &arm = root.attach<ColorMeshModelElement>("joint", "arm", Primitive3D::boxMesh({0, -1, 0}, {0.4f, 1, 0.4f}), Gray);
			arm.addCollisionGeometry(Geometry::Primitives::box({0, -1, 0}, {0.4f, 1, 0.4f}));
			_model = std::make_unique<ColorMeshModel3D>(builder.build());
			_model->synchronize();
			EXPECT_EQ(_model->graphicsCount(), 2u);
			_articulatedEntity = std::make_unique<Entity3D>("articulated obstacle");
			auto &collider = _articulatedEntity->addComponent<Model3DCollider>();
			collider.bind(_model.get());
			auto &renderer = _articulatedEntity->addComponent<ColorMeshModel3DRenderer>();
			renderer.bind(_model.get());
			EXPECT_EQ(collider.model(), _model.get());
			EXPECT_EQ(renderer.model(), _model.get());
			_engine.addEntity(_articulatedEntity.get());
			poseArticulation(90);
		}

		void poseArticulation(float angle)
		{
			_model->attachment("torso", "joint").setRotation(Vector3{0, 0, angle});
		}

		// Every frame is one complete query: a real registered source pose,
		// an entire requested motion, and the engine's first contact result.
		ShapeCastReport query(const Entity3D &source, const Collider &collider, const ShapeCasting::Motion &motion)
		{
			auto &requested = previewRequest(source, motion);
			const auto service = spk::services(&_engine)->shapeCast;
			const auto report = motion.rotation == ShapeCasting::Point{} ? service->all(collider, motion.translation) : service->allMotion(collider, motion);
			EXPECT_TRUE(report.unresolved.empty());
			for (const auto &hit : report.hits)
			{
				EXPECT_EQ(hit.moving.collider, &collider);
				EXPECT_NE(hit.participant.collider, &collider);
				EXPECT_GE(hit.geometry.time, 0);
				EXPECT_LE(hit.geometry.time, 1);
			}
			ShapeCasting::Result result;
			if (!report.unresolved.empty() && (report.hits.empty() || report.unresolved.front().geometry.time <= report.hits.front().geometry.time))
			{
				result = report.unresolved.front().geometry;
			}
			else if (!report.hits.empty())
			{
				result = report.hits.front().geometry;
			}
			_renderer.bindMotion(collider, motion, result, &requested);
			return report;
		}

		ShapeCastReport cast(const CollisionGeometry::Shape &shape, Vector3 position, const ShapeCasting::Point &motion, const Quaternion &rotation = Quaternion::identity())
		{
			const bool create = !_probe;
			if (create)
			{
				_probe = std::make_unique<Entity3D>("shape cast source");
			}
			_probe->transform().place(position);
			_probe->transform().setRotation(rotation);
			const auto select = [&](const auto &value) -> Collider & {
				using T = std::decay_t<decltype(value)>;
				if constexpr (std::is_same_v<T, CollisionGeometry::Box>)
				{
					auto &component = create ? _probe->addComponent<BoxCollider>() : *_probe->getComponent<BoxCollider>();
					component.setCenter(value.center);
					component.setSize(value.size);
					return component;
				}
				else if constexpr (std::is_same_v<T, CollisionGeometry::Sphere>)
				{
					auto &component = create ? _probe->addComponent<SphereCollider>() : *_probe->getComponent<SphereCollider>();
					component.setCenter(value.center);
					component.setRadius(value.radius);
					return component;
				}
				else if constexpr (std::is_same_v<T, CollisionGeometry::Capsule>)
				{
					auto &component = create ? _probe->addComponent<CapsuleCollider>() : *_probe->getComponent<CapsuleCollider>();
					component.setCenter(value.center);
					component.setRadius(value.radius);
					component.setHalfSegmentLength(value.halfSegmentLength);
					return component;
				}
				else
				{
					auto &component = create ? _probe->addComponent<MeshCollider>() : *_probe->getComponent<MeshCollider>();
					if (create)
					{
						component.bind(value);
					}
					return component;
				}
			};
			auto &collider = std::visit(select, shape);
			if (create)
			{
				_engine.addEntity(_probe.get());
			}
			const auto report = query(*_probe, collider, {.translation = motion});
			EXPECT_EQ(_probe->transform().position(), position);
			return report;
		}

		ShapeCastReport castComposite(Vector3 position, const ShapeCasting::Point &motion)
		{
			if (!_sourceModel)
			{
				Model3D::Blueprint::Builder builder;
				auto &root = builder.setRoot<Model3D::Blueprint::Element>("source");
				for (const float x : {-0.75f, 0.75f})
				{
					root.addCollisionGeometry(Geometry::Primitives::box({x, 0, 0}, {0.5f, 0.5f, 0.5f}));
				}
				_sourceModel = std::make_unique<Model3D::ObjectHeadless>(builder.build());
				_sourceEntity = std::make_unique<Entity3D>("moving composite");
				_sourceEntity->addComponent<Model3DCollider>().bind(_sourceModel.get());
				_engine.addEntity(_sourceEntity.get());
			}
			_sourceEntity->transform().place(position);
			const auto report = query(*_sourceEntity, *_sourceEntity->getComponent<Model3DCollider>(), {.translation = motion});
			EXPECT_EQ(_sourceEntity->transform().position(), position);
			return report;
		}

		sparkle_test::FramebufferImage capture()
		{
			auto &gl = sparkle_test::OpenGLTestContext::instance();
			gl.reset(ImageSize);
			_engine.refreshRenderSnapshot();
			const auto snapshot = _engine.latestRenderSnapshot();
			if (!snapshot)
			{
				throw std::runtime_error("Missing shape cast preview snapshot");
			}
			snapshot->execute(gl.renderContext());
			spk::ViewportUniformRenderCommand({.anchor = {0, 0}, .size = ImageSize}).execute(gl.renderContext());
			spk::DrawEngineViewCommand(_view->output(), {.anchor = {0, 0}, .size = ImageSize}).execute(gl.renderContext());
			gl.requireNoErrors();
			return gl.capture();
		}
	};

	void compare(const std::string &name, const std::vector<sparkle_test::FramebufferImage> &frames)
	{
		const auto category = std::filesystem::path("rendering/shape-casting");
		const auto expected = sparkle_test::expectedImagesDirectory() / category / (name + "_expected.gif");
		const auto actual = sparkle_test::freshResultFilePath(category, name + "_actual.gif");
		const auto diagnostics = sparkle_test::resultsDirectory() / category / (name + "_frames");
		sparkle_test::GifComparisonOptions options;
		options.image.rgbTolerance = 24;
		options.image.alphaTolerance = 8;
		options.maximumDifferentPixelsPerFrame = 150;
		options.frameDelayMs = 80;
		if (!std::filesystem::exists(expected))
		{
			sparkle_test::saveAnimationGif(frames, actual, options.frameDelayMs);
			ADD_FAILURE() << "Missing approved shape cast golden: " << expected << "; actual: " << actual;
		}
		else
		{
			const auto result = sparkle_test::compareAnimationGif(frames, expected, actual, diagnostics, options);
			EXPECT_EQ(result.expectedFrames, result.actualFrames);
			EXPECT_TRUE(result.matches) << actual;
		}
		sparkle_test::OpenGLTestContext::instance().reset();
	}

	void sweep(Scene &scene, const std::string &name, const CollisionGeometry::Shape &shape, const ShapeCasting::Point &motion, bool expectHit = true, bool expectMultiple = false, bool initial = false)
	{
		std::vector<sparkle_test::FramebufferImage> frames;
		bool sawHit = false, sawMultiple = false, sawInitial = false;
		for (int frame = 0; frame < FrameCount; ++frame)
		{
			SCOPED_TRACE(frame);
			const int step = sweepStep(frame);
			const Vector3 position = initial ? Vector3{-1.5f + 0.125f * step, 0, 0} : Vector3{-4, -1.8f + 0.3f * step, 0};
			const auto report = scene.cast(shape, position, motion);
			sawHit |= !report.hits.empty();
			sawMultiple |= report.hits.size() > 1;
			for (const auto &hit : report.hits)
			{
				EXPECT_GE(hit.geometry.time, 0);
				EXPECT_LE(hit.geometry.time, 1);
				sawInitial |= hit.geometry.time == 0;
			}
			frames.push_back(scene.capture());
		}
		EXPECT_EQ(sawHit, expectHit);
		EXPECT_EQ(sawMultiple, expectMultiple);
		if (initial)
		{
			EXPECT_TRUE(sawInitial);
		}
		EXPECT_NE(frames.front().pixels, frames[6].pixels);
		compare(name, frames);
	}
}

TEST(ShapeCastGoldenTest, BoxWall)
{
	Scene scene;
	scene.box({}, {0.4f, 1.5f, 2});
	sweep(scene, "BoxWall", CollisionGeometry::Box{}, {8, 0, 0});
}

TEST(ShapeCastGoldenTest, SphereBox)
{
	Scene scene;
	scene.box({}, {1, 1, 1});
	sweep(scene, "SphereBox", CollisionGeometry::Sphere{}, {8, 0, 0});
}

TEST(ShapeCastGoldenTest, CapsuleSphere)
{
	Scene scene;
	scene.sphere({}, 0.5f);
	sweep(scene, "CapsuleSphere", CollisionGeometry::Capsule{}, {8, 0, 0});
}

TEST(ShapeCastGoldenTest, PrimitiveMesh)
{
	Scene scene;
	scene.mesh();
	sweep(scene, "PrimitiveMesh", CollisionGeometry::Box{}, {8, 0, 0});
}

TEST(ShapeCastGoldenTest, ThinWall)
{
	Scene scene;
	scene.box({}, {0.02f, 2, 2});
	sweep(scene, "ThinWall", CollisionGeometry::Sphere{}, {9, 0, 0});
}

TEST(ShapeCastGoldenTest, InitialPenetration)
{
	Scene scene;
	scene.sphere({}, 0.8f);
	sweep(scene, "InitialPenetration", CollisionGeometry::Sphere{}, {5, 0, 0}, true, false, true);
}

TEST(ShapeCastGoldenTest, AffineObstacle)
{
	Scene scene;
	scene.box({}, {0.5f, 2, 1}, true);
	sweep(scene, "AffineObstacle", CollisionGeometry::Box{}, {8, 0, 0});
}

TEST(ShapeCastGoldenTest, MultipleObstacles)
{
	Scene scene;
	scene.box({}, {0.4f, 1.5f, 1});
	scene.box({2, 0, 0}, {0.4f, 1.5f, 1});
	sweep(scene, "MultipleObstacles", CollisionGeometry::Box{}, {8, 0, 0}, true, true);
}

TEST(ShapeCastGoldenTest, SimultaneousImpacts)
{
	Scene scene;
	scene.box({0, -0.75f, 0}, {0.4f, 0.6f, 1});
	scene.box({0, 0.75f, 0}, {0.4f, 0.6f, 1});
	sweep(scene, "SimultaneousImpacts", CollisionGeometry::Box{{}, {1, 2, 1}}, {8, 0, 0}, true, true);
}

TEST(ShapeCastGoldenTest, UnobstructedMotion)
{
	Scene scene;
	scene.box({0, 0, 3}, {1, 1, 1});
	sweep(scene, "UnobstructedMotion", CollisionGeometry::Sphere{}, {8, 0, 0}, false);
}

TEST(ShapeCastGoldenTest, Grazing)
{
	Scene scene;
	scene.box({}, {1, 1, 1});
	const CollisionGeometry::Sphere sphere{};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float height = 1.25f - step * 0.03125f;
		const auto report = scene.cast(sphere, {-4, height, 0}, {8, 0, 0});
		EXPECT_EQ(!report.hits.empty(), height <= 1);
		frames.push_back(scene.capture());
	}
	compare("Grazing", frames);
}

TEST(ShapeCastGoldenTest, VoxelTerrainOpening)
{
	Scene scene;
	scene.voxelOpening();
	sweep(scene, "VoxelTerrainOpening", CollisionGeometry::Box{{}, {0.5f, 0.5f, 0.5f}}, {8, 0, 0});
}

TEST(ChunkColliderShapeCastGoldenTest, VoxelTerrainOpening)
{
	Scene scene;
	scene.voxelOpening<ChunkCollider>();
	sweep(scene, "ChunkColliderVoxelTerrainOpening", CollisionGeometry::Box{{}, {0.5f, 0.5f, 0.5f}}, {8, 0, 0});
}

TEST(ShapeCastGoldenTest, ArticulatedModel)
{
	Scene scene(false);
	scene.articulated();
	sweep(scene, "ArticulatedModel", CollisionGeometry::Box{{}, {0.5f, 0.5f, 0.5f}}, {8, 0, 0}, true, true);
}

TEST(ShapeCastGoldenTest, ConvexPenetration)
{
	Scene scene;
	scene.box({}, {2, 2, 2});
	const CollisionGeometry::Box box{};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float x = -1.5f + 0.0625f * step;
		const auto report = scene.cast(box, {x, 0, 0}, {});
		ASSERT_EQ(report.hits.size(), 1u);
		const auto &geometry = report.hits.front().geometry;
		EXPECT_EQ(geometry.status, step == 0 ? ShapeCasting::Status::InitialContact : ShapeCasting::Status::InitialOverlap);
		ASSERT_TRUE(geometry.penetrationDepth);
		EXPECT_NEAR(*geometry.penetrationDepth, 0.0625 * step, 1e-6);
		frames.push_back(scene.capture());
	}
	EXPECT_NE(frames.front().pixels, frames[6].pixels);
	compare("ConvexPenetration", frames);
}

TEST(ShapeCastGoldenTest, MeshMeshSweep)
{
	Scene scene;
	scene.mesh();
	Geometry::Mesh::Builder builder;
	const auto a = builder.addVertex({0, -0.4f, -0.4f});
	const auto b = builder.addVertex({0, 0.4f, -0.4f});
	const auto c = builder.addVertex({0, 0, 0.4f});
	builder.addTriangle(a, b, c);
	const auto triangle = std::move(builder).build();
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float y = -2 + 0.25f * step;
		const auto report = scene.cast(triangle, {-4, y, 0}, {8, 0, 0});
		const bool intersects = y >= -1.4f && y <= 1.4f;
		ASSERT_EQ(report.hits.size(), intersects ? 1u : 0u);
		if (intersects)
		{
			EXPECT_NEAR(report.hits.front().geometry.time, 0.5, 1e-9);
			EXPECT_EQ(report.hits.front().geometry.status, ShapeCasting::Status::Impact);
		}
		frames.push_back(scene.capture());
	}
	EXPECT_NE(frames.front().pixels, frames[6].pixels);
	compare("MeshMeshSweep", frames);
}

TEST(ShapeCastGoldenTest, RotatedBoxPair)
{
	Scene scene;
	const CollisionGeometry::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
	scene.rotatedBox({}, b.size, -37);
	const auto target = Matrix4x4::rotation(0, 0, -37);
	const ShapeCasting::Point motion{8, 0, 0};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const auto start = Matrix4x4::translation(-4, -2.5f + 0.4f * step, 0) * Matrix4x4::rotation(0, 0, 23);
		const auto expected = sparkle_test::collision::planarBoxSweep(a, start, b, target, motion);
		const auto report = scene.cast(a, {-4, -2.5f + 0.4f * step, 0}, motion, Quaternion::fromEuler({0, 0, 23}));
		ASSERT_EQ(report.hits.size(), expected ? 1u : 0u);
		if (expected)
		{
			EXPECT_NEAR(report.hits.front().geometry.time, *expected, 1e-6);
		}
		frames.push_back(scene.capture());
	}
	compare("RotatedBoxPair", frames);
}

TEST(ShapeCastGoldenTest, CapsuleVoxelStairs)
{
	Scene scene;
	scene.voxelStairs();
	const CollisionGeometry::Capsule capsule{{}, 0.25f, 0.5f};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float height = 2.875f - 0.25f * step;
		const auto report = scene.cast(capsule, {-4, height, 0}, {8, 0, 0});
		EXPECT_EQ(!report.hits.empty(), height < 2.25f);
		frames.push_back(scene.capture());
	}
	compare("CapsuleVoxelStairs", frames);
}

TEST(ChunkColliderShapeCastGoldenTest, CapsuleVoxelStairs)
{
	Scene scene;
	scene.voxelStairs<ChunkCollider>();
	const CollisionGeometry::Capsule capsule{{}, 0.25f, 0.5f};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float height = 2.875f - 0.25f * step;
		const auto report = scene.cast(capsule, {-4, height, 0}, {8, 0, 0});
		EXPECT_EQ(!report.hits.empty(), height < 2.25f);
		frames.push_back(scene.capture());
	}
	compare("ChunkColliderCapsuleVoxelStairs", frames);
}

TEST(ShapeCastGoldenTest, NarrowPassage)
{
	Scene scene;
	scene.box({0, -1.25f, 0}, {2, 1.5f, 2});
	scene.box({0, 1.25f, 0}, {2, 1.5f, 2});
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float radius = 0.25f + 0.0625f * step;
		const auto report = scene.cast(CollisionGeometry::Sphere{{}, radius}, {-4, 0, 0}, {8, 0, 0});
		EXPECT_EQ(report.hits.size(), radius >= 0.5f ? 2u : 0u);
		frames.push_back(scene.capture());
	}
	compare("NarrowPassage", frames);
}

TEST(ShapeCastGoldenTest, MinimumTranslationPreview)
{
	Scene scene;
	scene.box({}, {2, 2, 2});
	const CollisionGeometry::Box box{};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const auto report = scene.cast(box, {-1.4375f + 0.0625f * step, 0, 0}, {});
		ASSERT_EQ(report.hits.size(), 1u);
		const auto &geometry = report.hits.front().geometry;
		ASSERT_EQ(geometry.status, ShapeCasting::Status::InitialOverlap);
		ASSERT_TRUE(geometry.normal && geometry.penetrationDepth);
		const double depth = *geometry.penetrationDepth;
		EXPECT_NEAR(depth, 0.0625 * (step + 1), 1e-6);
		const auto displacement = *geometry.normal * ShapeCasting::Point{depth + 0.001, depth + 0.001, depth + 0.001};
		scene.checkSeparatedSource(Vector3{-1.4375f + 0.0625f * step, 0, 0} + Vector3(displacement));
		scene.previewSeparation(geometry);
		frames.push_back(scene.capture());
	}
	compare("MinimumTranslationPreview", frames);
}

TEST(ShapeCastGoldenTest, CompositeSource)
{
	Scene scene;
	scene.box({}, {0.5f, 2, 2});
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float height = -1.75f + 0.25f * step;
		const auto report = scene.castComposite({-4, height, 0}, {8, 0, 0});
		ASSERT_EQ(report.hits.size(), std::abs(height) <= 1.25f ? 2u : 0u);
		if (!report.hits.empty())
		{
			EXPECT_EQ(report.hits[0].moving.geometryIndex, 1u);
			EXPECT_EQ(report.hits[1].moving.geometryIndex, 0u);
			EXPECT_NEAR(report.hits[0].geometry.distance, 2.75, 1e-6);
			EXPECT_NEAR(report.hits[1].geometry.distance, 4.25, 1e-6);
		}
		frames.push_back(scene.capture());
	}
	compare("CompositeSource", frames);
}

TEST(ShapeCastGoldenTest, CustomMeshOpening)
{
	Scene scene;
	scene.customMesh(sparkle_test::collision::wallWithOpening(true));
	const CollisionGeometry::Box box{{}, {0.5f, 0.5f, 0.5f}};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float height = -2.25f + 0.375f * step;
		const auto report = scene.cast(box, {-4, height, 0}, {8, 0, 0});
		EXPECT_EQ(!report.hits.empty(), std::abs(height) >= 0.75f);
		frames.push_back(scene.capture());
	}
	compare("CustomMeshOpening", frames);
}

TEST(ShapeCastGoldenTest, CapsuleEndCapGrazing)
{
	Scene scene;
	scene.sphere({}, 0.5f);
	const CollisionGeometry::Capsule capsule{{}, 0.25f, 0.5f};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float height = 1.5f - 0.125f * step;
		const auto report = scene.cast(capsule, {-4, height, 0}, {8, 0, 0});
		ASSERT_EQ(report.hits.size(), height <= 1.25f ? 1u : 0u);
		if (!report.hits.empty())
		{
			const double cap = (std::max)(0.0, static_cast<double>(height) - 0.5);
			EXPECT_NEAR(report.hits.front().geometry.distance, 4 - std::sqrt(0.5625 - cap * cap), 1e-8);
		}
		frames.push_back(scene.capture());
	}
	compare("CapsuleEndCapGrazing", frames);
}

TEST(ShapeCastGoldenTest, MirroredScaledObstacle)
{
	Scene scene;
	scene.mirroredBox({}, {1, 2, 2});
	const CollisionGeometry::Sphere sphere{};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float height = -1.5f + 0.25f * step;
		const auto report = scene.cast(sphere, {-4, height, 0}, {8, 0, 0});
		ASSERT_EQ(report.hits.size(), std::abs(height) <= 1 ? 1u : 0u);
		if (!report.hits.empty())
		{
			const double dy = (std::max)(0.0, std::abs(static_cast<double>(height)) - 0.5);
			EXPECT_NEAR(report.hits.front().geometry.distance, 3 - std::sqrt(0.25 - dy * dy), 1e-8);
		}
		frames.push_back(scene.capture());
	}
	compare("MirroredScaledObstacle", frames);
}

TEST(ShapeCastGoldenTest, DynamicArticulation)
{
	Scene scene(false);
	scene.articulated();
	const CollisionGeometry::Sphere sphere{{}, 0.1f};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		scene.poseArticulation(7.5f * step);
		const auto report = scene.cast(sphere, {1, 0, 3}, {0, 0, -6});
		if (step == 0)
		{
			EXPECT_TRUE(report.hits.empty());
		}
		if (step == 12)
		{
			ASSERT_EQ(report.hits.size(), 1u);
			EXPECT_NEAR(report.hits.front().geometry.distance, 2.7, 1e-5);
		}
		for (const auto &hit : report.hits)
		{
			EXPECT_EQ(hit.participant.elementName, "arm");
		}
		frames.push_back(scene.capture());
	}
	compare("DynamicArticulation", frames);
}

TEST(ShapeCastGoldenTest, MeshSeamCrossing)
{
	Scene scene;
	scene.mesh();
	const CollisionGeometry::Sphere sphere{};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const float height = -0.75f + 0.125f * step;
		const auto report = scene.cast(sphere, {-4, height, 0}, {8, 0, 0});
		ASSERT_EQ(report.hits.size(), 1u);
		EXPECT_NEAR(report.hits.front().geometry.distance, 3.5, 1e-5);
		frames.push_back(scene.capture());
	}
	compare("MeshSeamCrossing", frames);
}

namespace
{
	void Scene::sweepMotion(const std::string &name, Entity3D &body, const Collider &collider, const ShapeCasting::Motion &motion, std::size_t expectedHits, bool requireBoth)
	{
		const auto service = spk::services(&_engine);
		const auto initial = body.transform().modelMatrix();
		std::vector<sparkle_test::FramebufferImage> frames;
		for (int frame = 0; frame < FrameCount; ++frame)
		{
			SCOPED_TRACE(frame);
			const int step = sweepStep(frame);
			const double fraction = static_cast<double>(step) / (FrameCount / 2);
			auto request = motion;
			request.translation = motion.translation * ShapeCasting::Point{fraction, fraction, fraction};
			request.rotation = motion.rotation * ShapeCasting::Point{fraction, fraction, fraction};
			const auto report = query(body, collider, request);
			if (step == 12)
			{
				EXPECT_EQ(report.hits.size(), expectedHits);
				const auto nearest = service->shapeCast->castMotion(collider, request);
				EXPECT_TRUE(nearest.unresolved.empty());
				EXPECT_EQ(nearest.hits.size(), expectedHits == 0 ? 0u : 1u);
				if (!nearest.hits.empty() && !report.hits.empty())
				{
					EXPECT_EQ(nearest.hits.front().participant.collider, report.hits.front().participant.collider);
					EXPECT_DOUBLE_EQ(nearest.hits.front().geometry.time, report.hits.front().geometry.time);
				}
				if (requireBoth)
				{
					EXPECT_EQ(service->shapeCast->any(collider, request.translation), ShapeCastAnyResult::Miss);
					const ShapeCasting::Motion rotationOnly{.rotation = request.rotation, .pivot = request.pivot};
					EXPECT_EQ(service->shapeCast->anyMotion(collider, rotationOnly), ShapeCastAnyResult::Miss);
				}
			}
			EXPECT_EQ(body.transform().modelMatrix(), initial);
			frames.push_back(capture());
		}
		EXPECT_NE(frames.front().pixels, frames[6].pixels);
		compare(name, frames);
	}

	void Scene::angularSweep(const std::string &name, Vector3 start, Vector3 target, const ShapeCasting::Motion &motion, bool expectHit, bool requireBoth, Vector3 initialRotation)
	{
		auto entity = std::make_unique<Entity3D>("moving angular bar");
		entity->transform().place(start);
		entity->transform().setEulerRotation(initialRotation);
		auto &collider = entity->addComponent<BoxCollider>();
		const Vector3 size{4, 0.2f, 0.2f};
		collider.setSize(size);
		_engine.addEntity(entity.get());
		sphere(target, 0.25f);
		sweepMotion(name, *entity, collider, motion, expectHit ? 1u : 0u, requireBoth);
	}

	void Scene::sphereMotion(const std::string &name, Vector3 start, const std::vector<Vector3> &targets, const ShapeCasting::Motion &motion, std::size_t expectedHits, bool requireBoth)
	{
		auto entity = std::make_unique<Entity3D>("moving angular sphere");
		entity->transform().place(start);
		auto &collider = entity->addComponent<SphereCollider>();
		collider.setRadius(0.25f);
		_engine.addEntity(entity.get());
		for (const auto &target : targets)
		{
			sphere(target, 0.25f);
		}
		sweepMotion(name, *entity, collider, motion, expectedHits, requireBoth);
	}

	void Scene::capsuleMotion(const std::string &name, Vector3 target, const ShapeCasting::Motion &motion, bool expectHit, bool requireBoth)
	{
		auto entity = std::make_unique<Entity3D>("moving angular capsule");
		auto &collider = entity->addComponent<CapsuleCollider>();
		collider.setRadius(0.2f);
		collider.setHalfSegmentLength(1.0f);
		_engine.addEntity(entity.get());
		sphere(target, 0.25f);
		sweepMotion(name, *entity, collider, motion, expectHit ? 1u : 0u, requireBoth);
	}
}

TEST(ShapeCastGoldenTest, AngularBarImpact)
{
	Scene scene(false);
	scene.angularSweep("AngularBarImpact", {}, {0, 1.5f, 0}, {.rotation = {0, 0, 0.75 * std::numbers::pi_v<double>}}, true);
}

TEST(ShapeCastGoldenTest, AngularBarMiss)
{
	Scene scene(false);
	scene.angularSweep("AngularBarMiss", {}, {0, 3, 0}, {.rotation = {0, 0, 0.75 * std::numbers::pi_v<double>}}, false);
}

TEST(ShapeCastGoldenTest, CombinedBarImpact)
{
	Scene scene(false);
	scene.angularSweep("CombinedBarImpact", {}, {0, 1.5f, 0}, {.translation = {0.075, 0, 0}, .rotation = {0, 0, 0.75 * std::numbers::pi_v<double>}}, true);
}

TEST(ShapeCastGoldenTest, CombinedBarMiss)
{
	Scene scene(false);
	scene.angularSweep("CombinedBarMiss", {}, {0, 3, 0}, {.translation = {2, 0, 0}, .rotation = {0, 0, 0.75 * std::numbers::pi_v<double>}}, false, false, {0, 0, 20});
}

TEST(ShapeCastGoldenTest, CombinedBarRequiresBothMotions)
{
	Scene scene(false);
	scene.angularSweep("CombinedBarRequiresBothMotions", {}, {0, 1.5f, 1.5f}, {.translation = {0, 0, 2.25}, .rotation = {0, 0, 0.75 * std::numbers::pi_v<double>}}, true, true);
}

TEST(ShapeCastGoldenTest, CombinedBarObliqueAxisImpact)
{
	Scene scene(false);
	scene.angularSweep("CombinedBarObliqueAxisImpact", {}, {0.75f, 1, -1}, {.translation = {1.125, 0, 0}, .rotation = {0, 0.75 * std::numbers::pi_v<double> / std::sqrt(2.0), 0.75 * std::numbers::pi_v<double> / std::sqrt(2.0)}}, true);
}

TEST(ShapeCastGoldenTest, AngularSphereOffsetPivot)
{
	Scene scene(false);
	scene.sphereMotion("AngularSphereOffsetPivot", {3, 0, 0}, {{1, 2, 0}}, {.rotation = {0, 0, std::numbers::pi_v<double>}, .pivot = {1, 0, 0}}, 1);
}

TEST(ShapeCastGoldenTest, AngularSphereFullRevolution)
{
	Scene scene(false);
	scene.sphereMotion("AngularSphereFullRevolution", {2, 0, 0}, {{0, -2, 0}}, {.rotation = {0, 0, 2 * std::numbers::pi_v<double>}}, 1);
}

TEST(ShapeCastGoldenTest, CombinedHelicalSphereImpact)
{
	Scene scene(false);
	scene.sphereMotion("CombinedHelicalSphereImpact", {2, 0, 0}, {{0, 2, 1.5f}}, {.translation = {0, 0, 3}, .rotation = {0, 0, std::numbers::pi_v<double>}}, 1, true);
}

TEST(ShapeCastGoldenTest, CombinedHelicalSphereMiss)
{
	Scene scene(false);
	scene.sphereMotion("CombinedHelicalSphereMiss", {2, 0, 0}, {{0, -2, 1.5f}}, {.translation = {0, 0, 3}, .rotation = {0, 0, std::numbers::pi_v<double>}}, 0);
}

TEST(ShapeCastGoldenTest, CombinedHelicalSphereMultipleObstacles)
{
	Scene scene(false);
	scene.sphereMotion("CombinedHelicalSphereMultipleObstacles", {2, 0, 0}, {{-1.41421356f, 1.41421356f, 2.25f}, {1.41421356f, 1.41421356f, 0.75f}}, {.translation = {0, 0, 3}, .rotation = {0, 0, std::numbers::pi_v<double>}}, 2, true);
}

TEST(ShapeCastGoldenTest, CombinedCapsuleEndImpact)
{
	Scene scene(false);
	scene.capsuleMotion("CombinedCapsuleEndImpact", {1, 0, 1.5f}, {.translation = {0, 0, 2.25}, .rotation = {0, 0, 0.75 * std::numbers::pi_v<double>}}, true, true);
}

TEST(ShapeCastGoldenTest, CombinedCapsuleClearance)
{
	Scene scene(false);
	scene.capsuleMotion("CombinedCapsuleClearance", {1.8f, 0, 1.5f}, {.translation = {0, 0, 2.25}, .rotation = {0, 0, 0.75 * std::numbers::pi_v<double>}}, false);
}

TEST(ShapeCastGoldenTest, FixedSourceProgressiveTranslation)
{
	Scene scene;
	scene.box({}, {1, 1, 1});
	const CollisionGeometry::Box box{};
	const Vector3 start{-4, 0, 0};
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < FrameCount; ++frame)
	{
		const int step = sweepStep(frame);
		const double distance = 0.5 * step;
		const auto report = scene.cast(box, start, {distance, 0, 0});
		EXPECT_EQ(!report.hits.empty(), distance >= 3);
		if (!report.hits.empty())
		{
			EXPECT_NEAR(report.hits.front().geometry.time, 3 / distance, 1e-6);
		}
		frames.push_back(scene.capture());
	}
	compare("FixedSourceProgressiveTranslation", frames);
}
