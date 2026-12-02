#include <GL/glew.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/composite_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/transform3d.hpp"
#include "geometry/shadow_mesh.hpp"
#include "light/directional.hpp"
#include "primitive3d/mesh.hpp"
#include "rendering/command/draw_engine_view_command.hpp"
#include "rendering/command/viewport_uniform_render_command.hpp"
#include "rendering/engine/camera_component3d.hpp"
#include "rendering/engine/color_mesh_3d_renderer.hpp"
#include "rendering/engine/engine.hpp"
#include "shadow_map/contributor.hpp"
#include "shadow_map/rendering_system.hpp"
#include "sparkle_test/gif_comparison.hpp"
#include "sparkle_test/open_gl_test_context.hpp"
#include "sparkle_test/paths.hpp"

namespace
{
	using spk::CompositeCollider;
	using spk::Matrix4x4;
	using spk::Mesh3D;
	using spk::Vector3;
	constexpr spk::Vector2UInt ImageSize{320, 240};
	constexpr const char *Category = "rendering/collision";
	constexpr float FloorHeight = -2.0f;
	constexpr int HalfCycle = 16;

	enum class Shape
	{
		Box,
		Sphere,
		Capsule,
		Composite
	};

	enum class Motion
	{
		Translation,
		Rotation,
		ChildTransform,
		Geometry,
		Parent
	};

	enum class Contact
	{
		None,
		BroadPhase,
		Exact
	};

	constexpr spk::RGB Gray{0.62f, 0.65f, 0.70f};
	constexpr spk::RGB Blue{0.10f, 0.42f, 0.96f};
	constexpr spk::RGB Orange{1.0f, 0.50f, 0.06f};
	constexpr spk::RGB Red{0.94f, 0.08f, 0.12f};

	struct BodySpec
	{
		Shape shape;
		Vector3 start{};
		Vector3 end{};
		bool moving = false;
		Vector3 rotation{};
		Vector3 scale{1, 1, 1};
		Vector3 center{};
		Motion motion = Motion::Translation;
	};

	struct Scenario
	{
		std::string name;
		std::vector<BodySpec> bodies;
		bool expectBroadPhase = true;
	};

	struct Body
	{
		BodySpec spec;
		std::unique_ptr<spk::Entity3D> parent;
		std::unique_ptr<spk::Entity3D> entity;
		spk::Collider *collider;
		spk::ColorMesh3DRenderer *renderer;
		spk::ShadowMap::Contributor *shadow;
		std::unique_ptr<spk::Entity3D> boundsEntity;
		spk::ColorMesh3DRenderer *boundsRenderer = nullptr;
	};

	// This fixture only bakes rigid child transforms. Entity transforms,
	// including nonuniform scales, remain in the regular renderer.
	void appendMesh(Mesh3D::Builder &builder, const Mesh3D &mesh, const Matrix4x4 &matrix = Matrix4x4::identity())
	{
		const auto first = builder.addGeneratedVertices(mesh.vertexCount(), [&](std::size_t index) {
			const auto &vertex = mesh.vertices()[index];
			const auto p = matrix * spk::Vector4{vertex.position.x, vertex.position.y, vertex.position.z, 1};
			const auto n = matrix * spk::Vector4{vertex.normal.x, vertex.normal.y, vertex.normal.z, 0};
			return spk::Mesh3DVertex{{p.x, p.y, p.z}, {n.x, n.y, n.z}};
		});
		for (auto index : mesh.indices())
		{
			builder.addIndex(first + index);
		}
	}

	[[nodiscard]] Mesh3D compositeMesh(const CompositeCollider &composite)
	{
		Mesh3D::Builder builder;
		for (const auto &child : composite.children())
		{
			if (!child.enabled)
			{
				continue;
			}
			const auto buildMesh = [](const auto &shape) {
				using TShape = std::decay_t<decltype(shape)>;
				if constexpr (std::is_same_v<TShape, CompositeCollider::Box>)
				{
					return spk::Primitive3D::boxMesh(shape.center, shape.size);
				}
				else if constexpr (std::is_same_v<TShape, CompositeCollider::Sphere>)
				{
					return spk::Primitive3D::sphereMesh(shape.center, shape.radius);
				}
				else
				{
					return spk::Primitive3D::capsuleMesh(shape.center, shape.radius, shape.halfSegmentLength);
				}
			};
			const auto mesh = std::visit(buildMesh, child.shape);
			appendMesh(builder, mesh, child.localTransform);
		}
		return std::move(builder).build();
	}

	[[nodiscard]] Mesh3D boundsMesh(const spk::Geometry::AxisAlignedBox &bounds)
	{
		Mesh3D::Builder builder;
		const auto center = bounds.center();
		const auto size = bounds.size();
		constexpr float thickness = 0.035f;
		for (float a : {-0.5f, 0.5f})
		{
			for (float b : {-0.5f, 0.5f})
			{
				appendMesh(builder, spk::Primitive3D::boxMesh({center.x, center.y + a * size.y, center.z + b * size.z}, {size.x + thickness, thickness, thickness}));
				appendMesh(builder, spk::Primitive3D::boxMesh({center.x + a * size.x, center.y, center.z + b * size.z}, {thickness, size.y + thickness, thickness}));
				appendMesh(builder, spk::Primitive3D::boxMesh({center.x + a * size.x, center.y + b * size.y, center.z}, {thickness, thickness, size.z + thickness}));
			}
		}
		return std::move(builder).build();
	}

	[[nodiscard]] Body createBody(const BodySpec &spec)
	{
		std::unique_ptr<spk::Entity3D> parent;
		if (spec.motion == Motion::Parent)
		{
			parent = std::make_unique<spk::Entity3D>("Collision preview parent");
			parent->transform().place(spec.start);
		}
		auto entity = std::make_unique<spk::Entity3D>("Collision preview body", parent.get());
		entity->transform().place(parent ? Vector3{} : spec.start);
		entity->transform().setEulerRotation(spec.rotation);
		entity->transform().rescale(spec.scale);
		spk::Collider *collider = nullptr;
		Mesh3D mesh;
		switch (spec.shape)
		{
		case Shape::Box:
		{
			auto &box = entity->addComponent<spk::BoxCollider>();
			box.setCenter(spec.center);
			box.setSize({1.2f, 1.2f, 1.2f});
			collider = &box;
			mesh = spk::Primitive3D::boxMesh(box.center(), box.size());
			break;
		}
		case Shape::Sphere:
		{
			auto &sphere = entity->addComponent<spk::SphereCollider>();
			sphere.setCenter(spec.center);
			sphere.setRadius(0.6f);
			collider = &sphere;
			mesh = spk::Primitive3D::sphereMesh(sphere.center(), sphere.radius());
			break;
		}
		case Shape::Capsule:
		{
			auto &capsule = entity->addComponent<spk::CapsuleCollider>();
			capsule.setCenter(spec.center);
			capsule.setRadius(0.45f);
			capsule.setHalfSegmentLength(0.65f);
			collider = &capsule;
			mesh = spk::Primitive3D::capsuleMesh(capsule.center(), capsule.radius(), capsule.halfSegmentLength());
			break;
		}
		case Shape::Composite:
		{
			auto &composite = entity->addComponent<CompositeCollider>();
			composite.setChildren({{CompositeCollider::Box{{-1.35f, 0, 0}, {0.7f, 0.9f, 0.7f}}}, {CompositeCollider::Sphere{{1.35f, 0, 0}, 0.45f}}, {CompositeCollider::Capsule{{-1.35f, 0.65f, 0}, 0.28f, 0.3f}}});
			collider = &composite;
			mesh = compositeMesh(composite);
			break;
		}
		}
		auto &renderer = entity->addComponent<spk::ColorMesh3DRenderer>();
		renderer.bind(mesh);
		auto &shadow = entity->addComponent<spk::ShadowMap::Contributor>();
		shadow.bind(spk::ShadowMap::Mesh::from(mesh, [](const spk::Mesh3DVertex &vertex) {
			return vertex.position;
		}));
		shadow.setShadowMode(spec.moving ? spk::ShadowMap::Mode::Dynamic : spk::ShadowMap::Mode::Static);
		Body result{spec, std::move(parent), std::move(entity), collider, &renderer, &shadow, nullptr};
		if (spec.shape == Shape::Composite)
		{
			result.boundsEntity = std::make_unique<spk::Entity3D>("Aggregate bounds preview");
			result.boundsRenderer = &result.boundsEntity->addComponent<spk::ColorMesh3DRenderer>();
			result.boundsRenderer->setColor({0.82f, 0.82f, 0.82f});
		}
		return result;
	}

	class ColliderPreviewRenderer
	{
	private:
		spk::Engine &_engine;
		spk::Entity3D _cameraEntity{"Collision preview camera"};
		spk::Entity3D _floorEntity{"Collision preview floor"};
		spk::Entity3D _lightEntity{"Collision preview light"};
		spk::EngineView *_view = nullptr;

		[[nodiscard]] static spk::RGB _color(const Body &body, Contact contact)
		{
			if (!body.spec.moving)
			{
				return Gray;
			}
			switch (contact)
			{
			case Contact::Exact:
				return Red;
			case Contact::BroadPhase:
				return Orange;
			default:
				return Blue;
			}
		}

	public:
		explicit ColliderPreviewRenderer(spk::Engine &engine) :
			_engine(engine)
		{
			auto &camera = _cameraEntity.addComponent<spk::CameraComponent3D>();
			const Vector3 eye{5, 6, 11};
			_cameraEntity.transform().place(eye);
			_cameraEntity.transform().setRotation(spk::Quaternion::lookAt(eye, {0, -0.5f, 0}));
			camera.setOrthographic(-7.0f, 7.0f, -5.25f, 5.25f, 0.1f, 40);
			_engine.addEntity(&_cameraEntity);
			_view = &_engine.addView("collision", &camera, ImageSize);
			_view->setBackgroundColor({0.07f, 0.10f, 0.15f});
			_view->ambientLight().setColor({1, 1, 1});
			_view->ambientLight().setIntensity(0.42f);

			auto &floor = _floorEntity.addComponent<spk::ColorMesh3DRenderer>();
			floor.bind(spk::Primitive3D::boxMesh({0, FloorHeight - 0.05f, 0}, {18, 0.1f, 14}));
			floor.setColor({0.32f, 0.35f, 0.39f});
			_engine.addEntity(&_floorEntity);

			const Vector3 lightPosition{-4.5f, 10, 5.5f};
			_lightEntity.transform().place(lightPosition);
			_lightEntity.transform().setRotation(spk::Quaternion::lookAt(lightPosition, {}));
			auto &light = _lightEntity.addComponent<spk::Light::Directional>();
			light.setColor({1, 1, 1});
			light.setIntensity(0.85f);
			light.setCastsShadows(true);
			light.setShadowResolution(256);
			light.setShadowDistance(24.0f);
			light.setShadowFilter(spk::Light::ShadowFilter::PCF3x3);
			_engine.addEntity(&_lightEntity);
			_engine.addSystem<spk::ShadowMap::RenderingSystem>().setDirectionalCascadesEnabled(false);
		}

		~ColliderPreviewRenderer()
		{
			_engine.removeView("collision");
			_engine.removeEntity(&_cameraEntity);
			_engine.removeEntity(&_floorEntity);
			_engine.removeEntity(&_lightEntity);
		}

		[[nodiscard]] sparkle_test::FramebufferImage capture(const std::vector<Body> &bodies, const std::vector<Contact> &contacts)
		{
			for (std::size_t i = 0; i < bodies.size(); ++i)
			{
				bodies[i].renderer->setColor(_color(bodies[i], contacts[i]));
				if (bodies[i].boundsRenderer != nullptr)
				{
					bodies[i].boundsRenderer->bind(boundsMesh(bodies[i].collider->boundingBox()));
				}
			}
			auto &gl = sparkle_test::OpenGLTestContext::instance();
			gl.reset(ImageSize);
			_engine.refreshRenderSnapshot();
			const auto snapshot = _engine.latestRenderSnapshot();
			if (!snapshot)
			{
				throw std::runtime_error("Missing collision preview snapshot");
			}
			snapshot->execute(gl.renderContext());
			spk::ViewportUniformRenderCommand({.anchor = {0, 0}, .size = ImageSize}).execute(gl.renderContext());
			spk::DrawEngineViewCommand(_view->output(), {.anchor = {0, 0}, .size = ImageSize}).execute(gl.renderContext());
			gl.requireNoErrors();
			return gl.capture();
		}
	};

	[[nodiscard]] std::vector<Contact> queryContacts(const spk::EngineHeadless &engine, const std::vector<Body> &bodies)
	{
		std::vector<Contact> contacts(bodies.size(), Contact::None);
		for (std::size_t i = 0; i < bodies.size(); ++i)
		{
			const auto &body = bodies[i];
			std::vector<const spk::Collider *> candidates;
			EXPECT_TRUE(engine.queryColliders(body.collider->boundingBox(), [&](const spk::Collider &candidate) {
				if (&candidate != body.collider)
				{
					candidates.push_back(&candidate);
				}
				return true;
			}));
			std::size_t expectedCount = 0;
			for (std::size_t j = 0; j < bodies.size(); ++j)
			{
				if (i == j)
				{
					continue;
				}
				const bool expected = body.collider->boundingBox().overlaps(bodies[j].collider->boundingBox());
				const auto hits = std::count(candidates.begin(), candidates.end(), bodies[j].collider);
				EXPECT_EQ(hits, expected ? 1 : 0);
				expectedCount += expected ? 1u : 0u;
			}
			EXPECT_EQ(candidates.size(), expectedCount);
			if (!candidates.empty())
			{
				// Exact is reserved for the production narrow-phase API when available.
				contacts[i] = Contact::BroadPhase;
			}
		}
		return contacts;
	}

	[[nodiscard]] std::vector<Scenario> scenarios()
	{
		const std::vector<std::pair<Shape, std::string>> shapes{
			{Shape::Box, "Box"}, {Shape::Sphere, "Sphere"}, {Shape::Capsule, "Capsule"}};
		std::vector<Scenario> result;
		for (const auto &[fixed, fixedName] : shapes)
		{
			for (const auto &[moving, movingName] : shapes)
			{
				result.push_back({fixedName + "Vs" + movingName, {{fixed}, {moving, {-4, 0, 0.25f}, {4, 0, 0.25f}, true}}});
			}
		}
		result.push_back({"SphereDiagonalAABBOnly", {{Shape::Sphere}, {Shape::Sphere, {-4, 0.9f, 0.9f}, {4, 0.9f, 0.9f}, true}}});
		result.push_back({"SeparatedParallelPath", {{Shape::Box}, {Shape::Sphere, {-4, 0, 2.5f}, {4, 0, 2.5f}, true}}, false});
		result.push_back({"BoxFaceTangency", {{Shape::Box}, {Shape::Box, {-4, 0, 1.2f}, {4, 0, 1.2f}, true}}});
		result.push_back({"VerticalSpherePass", {{Shape::Sphere}, {Shape::Sphere, {0.5f, -1.3f, 0}, {0.5f, 3.2f, 0}, true}}});
		result.push_back({"RotatedBoxVsSphere", {{Shape::Box, {}, {}, false, {0, 35, 25}}, {Shape::Sphere, {-4, 0, 0.65f}, {4, 0, 0.65f}, true}}});
		result.push_back({"HorizontalCapsuleVsBox", {{Shape::Capsule, {}, {}, false, {0, 0, 90}}, {Shape::Box, {-4, 0, 0.25f}, {4, 0, 0.25f}, true}}});
		result.push_back({"NonUniformSphereVsCapsule", {{Shape::Sphere, {}, {}, false, {0, 35, 0}, {2, 0.8f, 0.8f}}, {Shape::Capsule, {-4, 0, 0}, {4, 0, 0}, true}}});
		result.push_back({"MirroredOffsetBoxVsSphere", {{Shape::Box, {}, {}, false, {0, 35, 0}, {-1.5f, 1, 1}, {0.5f, 0, 0}}, {Shape::Sphere, {-4, 0, 0}, {4, 0, 0}, true}}});
		result.push_back({"ThreeFixedObstacles", {{Shape::Box, {-2.6f, 0, 0}}, {Shape::Sphere}, {Shape::Capsule, {2.6f, 0, 0}}, {Shape::Sphere, {-5, 0, 0.35f}, {5, 0, 0.35f}, true}}});
		result.push_back({"TwoMovingOppositeDirections", {{Shape::Sphere, {-4, 0, 0.25f}, {4, 0, 0.25f}, true}, {Shape::Capsule, {4, 0, -0.25f}, {-4, 0, -0.25f}, true}}});
		result.push_back({"CrossingMovingPaths", {{Shape::Box, {-4, 0, 0}, {4, 0, 0}, true}, {Shape::Sphere, {0, 0, -3}, {0, 0, 3}, true}}});
		result.push_back({"MultipleMovingAndFixed", {{Shape::Capsule}, {Shape::Box, {-4, 0, 0.4f}, {4, 0, 0.4f}, true}, {Shape::Sphere, {0, 0, -3.5f}, {0, 0, 3.5f}, true}, {Shape::Box, {2.5f, 0, 2.0f}}}});
		result.push_back({"TwoMovingNeverTouch", {{Shape::Box, {-4, 0, -2}, {4, 0, -2}, true}, {Shape::Sphere, {4, 0, 2}, {-4, 0, 2}, true}}, false});
		for (const auto &[fixed, name] : shapes)
		{
			result.push_back({name + "VsComposite", {{fixed}, {Shape::Composite, {-4, 0, 0}, {4, 0, 0}, true}}});
		}
		result.push_back({"CompositeVsComposite", {{Shape::Composite}, {Shape::Composite, {-5, 0, 0}, {5, 0, 0}, true}}});
		result.push_back({"CompositeAggregateGap", {{Shape::Sphere}, {Shape::Composite, {0, 0, -3}, {0, 0, 3}, true}}});
		result.push_back({"CompositeRotating", {{Shape::Box}, {.shape = Shape::Composite, .start = {-4, 0, 0}, .end = {4, 0, 0}, .moving = true, .motion = Motion::Rotation}}});
		result.push_back({"CompositeChildTransform", {{Shape::Sphere}, {.shape = Shape::Composite, .start = {-4, 0, 0}, .end = {4, 0, 0}, .moving = true, .motion = Motion::ChildTransform}}});
		result.push_back({"CompositeGeometryEdit", {{Shape::Capsule}, {.shape = Shape::Composite, .start = {-4, 0, 0}, .end = {4, 0, 0}, .moving = true, .motion = Motion::Geometry}}});
		result.push_back({"CompositeParentTransform", {{Shape::Box}, {.shape = Shape::Composite, .start = {-4, 0, 0}, .end = {4, 0, 0}, .moving = true, .motion = Motion::Parent}}});
		result.push_back({"CompositeSeparatedPath", {{Shape::Box}, {Shape::Composite, {-4, 0, 3}, {4, 0, 3}, true}}, false});
		return result;
	}
}

class ColliderGoldenTest : public ::testing::TestWithParam<Scenario>
{
};

TEST_P(ColliderGoldenTest, BroadPhaseAnimation)
{
	const auto &scenario = GetParam();
	spk::Engine engine;
	std::vector<Body> bodies;
	for (const auto &spec : scenario.bodies)
	{
		bodies.push_back(createBody(spec));
		auto &body = bodies.back();
		engine.addEntity(body.parent ? body.parent.get() : body.entity.get());
		if (body.boundsEntity)
		{
			engine.addEntity(body.boundsEntity.get());
		}
	}
	ASSERT_EQ(engine.registeredColliderCount(), bodies.size());

	ColliderPreviewRenderer renderer(engine);
	std::vector<sparkle_test::FramebufferImage> frames;
	bool sawBlue = false;
	bool sawOrange = false;
	for (int frame = 0; frame < 2 * HalfCycle; ++frame)
	{
		SCOPED_TRACE(frame);
		const int step = frame <= HalfCycle ? frame : 2 * HalfCycle - frame;
		const float t = static_cast<float>(step) / HalfCycle;
		for (auto &body : bodies)
		{
			if (body.spec.moving)
			{
				const auto position = Vector3::lerp(body.spec.start, body.spec.end, t);
				if (body.parent)
				{
					body.parent->transform().place(position);
					body.parent->transform().rescale({1, 1 + t * 0.5f, 1});
					body.parent->transform().setEulerRotation({0, 45 * t, 0});
				}
				else
				{
					body.entity->transform().place(position);
				}
				if (body.spec.motion == Motion::Rotation)
				{
					body.entity->transform().setEulerRotation({0, 90 * t, 0});
				}
				if (body.spec.motion == Motion::ChildTransform || body.spec.motion == Motion::Geometry)
				{
					auto &composite = static_cast<CompositeCollider &>(*body.collider);
					auto child = composite.children()[1];
					if (body.spec.motion == Motion::ChildTransform)
					{
						child.localTransform = Matrix4x4::translation({0, t, t});
					}
					else
					{
						child.shape = CompositeCollider::Sphere{{1.35f, 0, 0}, 0.45f + 0.4f * t};
					}
					composite.setChild(1, child);
					const auto mesh = compositeMesh(composite);
					body.renderer->bind(mesh);
					body.shadow->bind(spk::ShadowMap::Mesh::from(mesh, [](const spk::Mesh3DVertex &vertex) {
						return vertex.position;
					}));
				}
			}
		}
		const auto contacts = queryContacts(engine, bodies);
		if (scenario.name == "CompositeAggregateGap")
		{
			const auto &composite = static_cast<const CompositeCollider &>(*bodies[1].collider);
			for (std::size_t i = 0; i < composite.children().size(); ++i)
			{
				EXPECT_FALSE(composite.childBoundingBox(i).overlaps(bodies[0].collider->boundingBox()));
			}
		}
		for (std::size_t i = 0; i < bodies.size(); ++i)
		{
			if (bodies[i].spec.moving)
			{
				sawBlue |= contacts[i] == Contact::None;
				sawOrange |= contacts[i] == Contact::BroadPhase;
				EXPECT_NE(contacts[i], Contact::Exact);
			}
		}
		frames.push_back(renderer.capture(bodies, contacts));
	}
	EXPECT_TRUE(sawBlue);
	EXPECT_EQ(sawOrange, scenario.expectBroadPhase);
	ASSERT_EQ(frames.size(), static_cast<std::size_t>(2 * HalfCycle));
	EXPECT_NE(frames.front().pixels, frames[HalfCycle].pixels);
	EXPECT_EQ(frames[1].pixels, frames.back().pixels);

	const auto expected = sparkle_test::expectedImagesDirectory() / Category / (scenario.name + "_expected.gif");
	const auto actual = sparkle_test::freshResultFilePath(Category, scenario.name + "_actual.gif");
	const auto diagnostics = sparkle_test::resultsDirectory() / Category / (scenario.name + "_frames");
	sparkle_test::GifComparisonOptions options;
	options.image.rgbTolerance = 24;
	options.image.alphaTolerance = 8;
	options.maximumDifferentPixelsPerFrame = 150;
	options.frameDelayMs = 80;
	if (!std::filesystem::exists(expected))
	{
		sparkle_test::saveAnimationGif(frames, actual, options.frameDelayMs);
		ADD_FAILURE() << "Missing approved collider golden: " << expected << "; actual: " << actual;
	}
	else
	{
		const auto comparison = sparkle_test::compareAnimationGif(frames, expected, actual, diagnostics, options);
		EXPECT_EQ(comparison.expectedFrames, comparison.actualFrames);
		EXPECT_TRUE(comparison.matches) << "Collider golden mismatch: " << actual << "; diagnostics: " << diagnostics;
	}
	sparkle_test::OpenGLTestContext::instance().reset();
}

INSTANTIATE_TEST_SUITE_P(
	Scenarios,
	ColliderGoldenTest,
	::testing::ValuesIn(scenarios()),
	[](const ::testing::TestParamInfo<Scenario> &info) {
		return info.param.name;
	});
