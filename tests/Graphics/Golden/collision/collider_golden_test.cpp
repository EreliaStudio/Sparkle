#include <GL/glew.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/model_3d_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/transform3d.hpp"
#include "geometry/shadow_mesh.hpp"
#include "light/directional.hpp"
#include "model3d/animator.hpp"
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
		Capsule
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
		std::unique_ptr<spk::Entity3D> entity;
		spk::Collider *collider;
		spk::ColorMesh3DRenderer *renderer;
	};

	[[nodiscard]] Body createBody(const BodySpec &spec)
	{
		auto entity = std::make_unique<spk::Entity3D>("Collision preview body");
		entity->transform().place(spec.start);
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
		}
		auto &renderer = entity->addComponent<spk::ColorMesh3DRenderer>();
		renderer.bind(mesh);
		auto &shadow = entity->addComponent<spk::ShadowMap::Contributor>();
		shadow.bind(spk::ShadowMap::Mesh::from(mesh, [](const spk::Mesh3DVertex &vertex) {
			return vertex.position;
		}));
		shadow.setShadowMode(spec.moving ? spk::ShadowMap::Mode::Dynamic : spk::ShadowMap::Mode::Static);
		return {spec, std::move(entity), collider, &renderer};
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
			}
			return capture();
		}

		[[nodiscard]] sparkle_test::FramebufferImage capture()
		{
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
		engine.addEntity(bodies.back().entity.get());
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
				body.entity->transform().place(Vector3::lerp(body.spec.start, body.spec.end, t));
			}
		}
		const auto contacts = queryContacts(engine, bodies);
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

namespace
{
	using spk::Model3D::Animation;
	using spk::Model3D::Animator;
	using spk::Model3D::Blueprint;
	using spk::Model3D::ObjectHeadless;

	void saveColliderGolden(const std::string &name, const std::vector<sparkle_test::FramebufferImage> &frames)
	{
		const auto expected = sparkle_test::expectedImagesDirectory() / Category / (name + "_expected.gif");
		const auto actual = sparkle_test::freshResultFilePath(Category, name + "_actual.gif");
		const auto diagnostics = sparkle_test::resultsDirectory() / Category / (name + "_frames");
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
			EXPECT_TRUE(comparison.matches) << "Collider golden mismatch: " << actual;
		}
		sparkle_test::OpenGLTestContext::instance().reset();
	}

	class VisualElement final : public Blueprint::Element
	{
	public:
		Mesh3D mesh;

		VisualElement(std::string name, Mesh3D visual) :
			Element(std::move(name)),
			mesh(std::move(visual))
		{
		}
	};

	Blueprint articulatedCharacter()
	{
		Blueprint::Builder builder;
		auto &torso = builder.setRoot<VisualElement>("torso", spk::Primitive3D::boxMesh({}, {1, 2, 1}));
		torso.addCollisionGeometry(spk::CollisionGeometry::Box{{}, {1, 2, 1}});
		torso.addAttachmentPoint("shoulder", {0.5f, 0.75f, 0});
		auto &arm = torso.attach<VisualElement>("shoulder", "arm", spk::Primitive3D::boxMesh({0, -0.5f, 0}, {0.2f, 1, 0.2f}));
		arm.addCollisionGeometry(spk::CollisionGeometry::Box{{0, -0.5f, 0}, {0.2f, 1, 0.2f}});
		arm.addAttachmentPoint("wrist", {0, -1, 0});
		auto &hand = arm.attach<VisualElement>("wrist", "hand", spk::Primitive3D::sphereMesh({0, -0.15f, 0}, 0.15f));
		hand.addCollisionGeometry(spk::CollisionGeometry::Sphere{{0, -0.15f, 0}, 0.15f});
		return builder.build();
	}

	void appendVisual(Mesh3D::Builder &builder, const ObjectHeadless::ElementNode &node)
	{
		const auto &mesh = static_cast<const VisualElement &>(node.definition()).mesh;
		const auto &matrix = node.globalTransform();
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

	Body createCharacter(const ObjectHeadless &model, const Vector3 &position, const Vector3 &rotation = {})
	{
		auto entity = std::make_unique<spk::Entity3D>("Articulated collision preview");
		entity->transform().place(position);
		entity->transform().setEulerRotation(rotation);
		auto &collider = entity->addComponent<spk::Model3DCollider>();
		collider.bind(&model);
		auto &renderer = entity->addComponent<spk::ColorMesh3DRenderer>("torso preview");
		return {{Shape::Box, position, position, true}, std::move(entity), &collider, &renderer};
	}

	constexpr std::array<const char *, 3> PartNames{"torso", "arm", "hand"};
	using PartRenderers = std::array<spk::ColorMesh3DRenderer *, PartNames.size()>;
	using PartContacts = std::array<bool, PartNames.size()>;
	using PartBounds = std::array<spk::Geometry::AxisAlignedBox, PartNames.size()>;

	PartRenderers createPartRenderers(Body &body)
	{
		return {body.renderer, &body.entity->addComponent<spk::ColorMesh3DRenderer>("arm preview"), &body.entity->addComponent<spk::ColorMesh3DRenderer>("hand preview")};
	}

	// Visual geometry is independent of collision geometry. Each part's
	// color represents its own candidate overlap, never the model AABB.
	void refreshCharacter(const ObjectHeadless &model, const PartRenderers &renderers)
	{
		for (std::size_t i = 0; i < PartNames.size(); ++i)
		{
			Mesh3D::Builder mesh;
			appendVisual(mesh, model.element(PartNames[i]));
			renderers[i]->bind(std::move(mesh).build());
 
		}
	}

	class ContactColor
	{
	private:
		std::size_t _aabb = 0;
		std::size_t _exact = 0;
		std::vector<spk::Collider::ContactContract> _contracts;
		spk::ColorMesh3DRenderer &_renderer;

		void _refresh()
		{
			_renderer.setColor(_exact != 0 ? Red : (_aabb != 0 ? Orange : Blue));
		}

	public:
		template <typename T>
		ContactColor(T &source, spk::ColorMesh3DRenderer &renderer) :
			_renderer(renderer)
		{
			_contracts.push_back(source.subscribeToAABBEnter([this](const spk::AABBHit &) {
				++_aabb;
				_refresh();
			}));
			_contracts.push_back(source.subscribeToAABBExit([this](const spk::AABBHit &) {
				EXPECT_GT(_aabb, 0u);
				if (_aabb != 0)
				{
					--_aabb;
				}
				_refresh();
			}));
			_contracts.push_back(source.subscribeToCollisionEnter([this](const spk::CollisionHit &) {
				++_exact;
				_refresh();
			}));
			_contracts.push_back(source.subscribeToCollisionExit([this](const spk::CollisionHit &) {
				EXPECT_GT(_exact, 0u);
				if (_exact != 0)
				{
					--_exact;
				}
				_refresh();
			}));
			_refresh();
		}

		[[nodiscard]] bool overlapping() const noexcept
		{
			return _aabb != 0;
		}

		[[nodiscard]] bool colliding() const noexcept
		{
			return _exact != 0;
		}
	};

	using PartColors = std::array<std::unique_ptr<ContactColor>, PartNames.size()>;

	PartColors subscribePartColors(Body &body, const PartRenderers &renderers)
	{
		auto &collider = static_cast<spk::Model3DCollider &>(*body.collider);
		PartColors colors;
		for (std::size_t i = 0; i < PartNames.size(); ++i)
		{
			auto element = collider.element(PartNames[i]);
			colors[i] = std::make_unique<ContactColor>(element, *renderers[i]);
		}
		return colors;
	}

	PartBounds partBounds(const ObjectHeadless &model, const Body &body)
	{
		PartBounds result;
		const auto &collider = static_cast<const spk::Model3DCollider &>(*body.collider);
		for (std::size_t i = 0; i < PartNames.size(); ++i)
		{
			const auto &element = model.element(PartNames[i]);
			result[i] = collider.geometryBoundingBox(element, element.definition().collisionGeometries().front());
		}
		return result;
	}

	bool anyContact(const PartContacts &contacts)
	{
		return std::ranges::any_of(contacts, [](bool contact) {
			return contact;
		});
	}

	Animation armMotion(float from, float to)
	{
		Animation::Builder builder;
		builder.addStep({.time = 0.0f, .articulations = {{"torso", "shoulder", spk::Quaternion::fromEuler({0, 0, from})}}});
		builder.addStep({.time = 1.0f, .articulations = {{"torso", "shoulder", spk::Quaternion::fromEuler({0, 0, to})}}});
		return builder.build();
	}

	Animator armAnimator(ObjectHeadless &model)
	{
		auto animator = Animator::Builder().addAnimation("raise", armMotion(0, 90)).addAnimation("lower", armMotion(90, 0)).build();
		animator.bind(model);
		return animator;
	}
}

TEST(ColliderArticulationGoldenTest, EntityRotationMovesLongBoxAwayFromSphere)
{
	spk::Engine engine;
	std::vector<Body> bodies;
	bodies.push_back(createBody({Shape::Box, {}, {}, true, {}, {3.0f, 0.3f, 0.5f}}));
	bodies.push_back(createBody({Shape::Sphere, {1.65f, -0.5f, 0}}));
	ContactColor rotatingColor(*bodies[0].collider, *bodies[0].renderer);
	bodies[1].renderer->setColor(Gray);
	for (const auto &body : bodies)
	{
		engine.addEntity(body.entity.get());
	}
	ColliderPreviewRenderer renderer(engine);
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < 32; ++frame)
	{
		const float angle = 90.0f * static_cast<float>((std::min)(frame, 16)) / 16.0f;
		bodies[0].entity->transform().setEulerRotation({0, 0, angle});
		const auto contacts = queryContacts(engine, bodies);
		if (frame == 0 || frame == 16 || frame == 31)
		{
			EXPECT_EQ(contacts[0], frame == 0 ? Contact::BroadPhase : Contact::None);
		}
		EXPECT_EQ(rotatingColor.overlapping(), contacts[0] == Contact::BroadPhase);
		frames.push_back(renderer.capture());
	}
	saveColliderGolden("EntityRotationLongBoxVsSphere", frames);
}

TEST(ColliderArticulationGoldenTest, ArticulatedHandReachesWall)
{
	ObjectHeadless model(articulatedCharacter());
	auto animator = armAnimator(model);
	spk::Engine engine;
	std::vector<Body> bodies;
	bodies.push_back(createCharacter(model, {}));
	const auto parts = createPartRenderers(bodies[0]);
	const auto colors = subscribePartColors(bodies[0], parts);
	bodies.push_back(createBody({Shape::Box, {1.95f, 0.75f, 0}, {}, false, {}, {0.4f, 2.0f, 1.0f}}));
	for (const auto &body : bodies)
	{
		engine.addEntity(body.entity.get());
	}
	ColliderPreviewRenderer renderer(engine);
	std::vector<sparkle_test::FramebufferImage> frames;
	animator.play("raise");
	for (int frame = 0; frame <= 32; ++frame)
	{
		if (frame == 17)
		{
			animator.play("lower");
		}
		if (frame > 0)
		{
			animator.update(1.0f / 16.0f);
		}
		const auto contacts = queryContacts(engine, bodies);
		SCOPED_TRACE(frame);
		const auto bounds = partBounds(model, bodies[0]);
		PartContacts partContacts{};
		for (std::size_t i = 0; i < PartNames.size(); ++i)
		{
			partContacts[i] = bounds[i].overlaps(bodies[1].collider->boundingBox());
		}
		EXPECT_FALSE(partContacts[0]);
		EXPECT_FALSE(partContacts[1]);
		EXPECT_TRUE(!anyContact(partContacts) || contacts[0] == Contact::BroadPhase);
		const bool handContact = partContacts[2];
		if (frame == 0 || frame == 16 || frame == 32)
		{
			EXPECT_EQ(handContact, frame == 16);
			EXPECT_EQ(contacts[0], frame == 16 ? Contact::BroadPhase : Contact::None);
		}
		for (std::size_t i = 0; i < PartNames.size(); ++i)
		{
			EXPECT_EQ(colors[i]->overlapping(), partContacts[i]);
		}
		if (frame == 16)
		{
			EXPECT_TRUE(colors[2]->colliding());
		}
		refreshCharacter(model, parts);
		bodies[1].renderer->setColor(Gray);
		frames.push_back(renderer.capture());
	}
	saveColliderGolden("ArticulatedHandVsWall", frames);
}

TEST(ColliderArticulationGoldenTest, SequentialHandContactWithStationaryFirstModel)
{
	ObjectHeadless first(articulatedCharacter());
	ObjectHeadless second(articulatedCharacter());
	auto firstAnimator = armAnimator(first);
	auto secondAnimator = armAnimator(second);
	spk::Engine engine;
	std::vector<Body> bodies;
	bodies.push_back(createCharacter(first, {-1.75f, 0, 0}));
	bodies.push_back(createCharacter(second, {1.75f, 0, 0}, {0, 180, 0}));
	const auto firstParts = createPartRenderers(bodies[0]);
	const auto secondParts = createPartRenderers(bodies[1]);
	const auto firstColors = subscribePartColors(bodies[0], firstParts);
	const auto secondColors = subscribePartColors(bodies[1], secondParts);
	for (const auto &body : bodies)
	{
		engine.addEntity(body.entity.get());
	}
	ColliderPreviewRenderer renderer(engine);
	std::vector<sparkle_test::FramebufferImage> frames;
	firstAnimator.play("raise");
	int firstEditions = 0;
	bool sawAggregateOnly = false;
	bool sawPartContact = false;
	auto contract = bodies[0].collider->subscribeToEdition([&](const spk::Collider &) {
		++firstEditions;
	});
	for (int frame = 0; frame <= 52; ++frame)
	{
		if (frame > 0 && frame <= 16)
		{
			firstAnimator.update(1.0f / 16.0f);
		}
		if (frame == 20)
		{
			EXPECT_FALSE(firstAnimator.playing("raise"));
			firstEditions = 0;
			secondAnimator.play("raise");
		}
		if (frame == 37)
		{
			secondAnimator.play("lower");
		}
		if (frame > 20)
		{
			secondAnimator.update(1.0f / 16.0f);
		}
		SCOPED_TRACE(frame);
		const auto contacts = queryContacts(engine, bodies);
		const auto firstBounds = partBounds(first, bodies[0]);
		const auto secondBounds = partBounds(second, bodies[1]);
		PartContacts firstContacts{};
		PartContacts secondContacts{};
		for (std::size_t i = 0; i < PartNames.size(); ++i)
		{
			for (std::size_t j = 0; j < PartNames.size(); ++j)
			{
				if (firstBounds[i].overlaps(secondBounds[j]))
				{
					EXPECT_EQ(i, 2u);
					EXPECT_EQ(j, 2u);
					firstContacts[i] = true;
					secondContacts[j] = true;
				}
			}
		}
		const bool handContact = firstContacts[2] && secondContacts[2];
		EXPECT_EQ(firstContacts, secondContacts);
		EXPECT_TRUE(!anyContact(firstContacts) || contacts[0] == Contact::BroadPhase);
		EXPECT_TRUE(!anyContact(secondContacts) || contacts[1] == Contact::BroadPhase);
		sawAggregateOnly |= contacts[0] == Contact::BroadPhase && !anyContact(firstContacts);
		sawPartContact |= handContact;
		if (frame == 0 || frame == 16 || frame == 36 || frame == 52)
		{
			EXPECT_EQ(handContact, frame == 36);
			EXPECT_EQ(contacts[0], frame == 36 ? Contact::BroadPhase : Contact::None);
			EXPECT_EQ(contacts[1], contacts[0]);
		}
		if (frame >= 20)
		{
			EXPECT_EQ(firstEditions, 0);
		}
		for (std::size_t i = 0; i < PartNames.size(); ++i)
		{
			EXPECT_EQ(firstColors[i]->overlapping(), firstContacts[i]);
			EXPECT_EQ(secondColors[i]->overlapping(), secondContacts[i]);
			EXPECT_EQ(firstColors[i]->colliding(), secondColors[i]->colliding());
		}
		if (frame == 36)
		{
			EXPECT_TRUE(firstColors[2]->colliding());
			EXPECT_TRUE(secondColors[2]->colliding());
		}
		refreshCharacter(first, firstParts);
		refreshCharacter(second, secondParts);
		frames.push_back(renderer.capture());
	}
	EXPECT_TRUE(sawAggregateOnly);
	EXPECT_TRUE(sawPartContact);
	saveColliderGolden("SequentialArticulatedHandContact", frames);
}
