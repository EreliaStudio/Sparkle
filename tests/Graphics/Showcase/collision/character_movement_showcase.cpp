#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "application/runtime/application.hpp"
#include "application/input/device_context.hpp"
#include "engine/engine_runtime/engine.hpp"
#include "engine/engine_widget/engine_widget.hpp"
#include "engine/rendering/camera_component3d.hpp"
#include "engine/rendering/3d/color_mesh_3d_renderer.hpp"
#include "core/geometry/primitive_mesh.hpp"
#include "mesh_preview.hpp"
#include "core/runtime/update_context.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/light/directional.hpp"
#include "engine/physics/physics_component3d.hpp"
#include "engine/physics/physics_system3d.hpp"
#include "engine/ecs3d/transform3d.hpp"

namespace
{
	using namespace spk;
	using Clock = std::chrono::steady_clock;
	constexpr auto FixedTick = std::chrono::milliseconds(16);
	constexpr auto MaximumFrame = std::chrono::milliseconds(250);
	constexpr float WalkSpeed = 4;
	constexpr float JumpSpeed = 5;
	constexpr Vector3 Spawn{0, 0.8f, 6};
	constexpr Vector2UInt Resolution{960, 540};

	// Application-side control only. Sparkle supplies generic physics.
	class TraversalShowcase final : public Widget
	{
	private:
		Engine _engine;
		Entity3D _camera{"camera"};
		Entity3D _light{"light"};
		std::vector<std::unique_ptr<Entity3D>> _objects;
		Entity3D *_player = nullptr;
		PhysicsComponent3D *_physics = nullptr;
		ColorMesh3DRenderer *_playerRenderer = nullptr;
		EngineWidget _viewport;
		Clock::duration _accumulator{};
		Clock::duration _simulationTime{};
		bool _previousSpace = false;
		bool _previousF = false;
		bool _jumpPending = false;
		bool _firstPerson = false;

		Entity3D &add(const std::string &name, const Vector3 &position, const Geometry::Mesh &mesh, const RGB &color)
		{
			auto object = std::make_unique<Entity3D>(name);
			object->transform().place(position);
			auto &collider = object->addComponent<MeshCollider>();
			collider.bind(mesh);
			collider.setGroupMask(PhysicsComponent3D::PhysicsMask);
			auto &renderer = object->addComponent<ColorMesh3DRenderer>();
			renderer.bind(sparkle_test::collision::previewMesh(mesh));
			renderer.setColor(color);
			_engine.addEntity(object.get());
			_objects.push_back(std::move(object));
			return *_objects.back();
		}

		Entity3D &box(const std::string &name, const Vector3 &position, const Vector3 &size, const RGB &color = {0.5f, 0.5f, 0.5f})
		{
			return add(name, position, Geometry::Primitives::box({}, size), color);
		}

		void camera()
		{
			const auto position = _player->transform().position();
			const auto eye = position + (_firstPerson ? Vector3{0, 0.65f, 0} : Vector3{0, 3.2f, 5.5f});
			const auto target = position + (_firstPerson ? Vector3{0, 0.65f, -1} : Vector3{0, 0.4f, -1});
			_camera.transform().place(eye);
			_camera.transform().setRotation(Quaternion::lookAt(eye, target));
		}

		void tick(const Keyboard &keyboard, Profiler &profiler)
		{
			const auto pressed = [&](Keyboard::Key key) {
				return keyboard[key] == InputState::Down ? 1.0f : 0.0f;
			};
			Vector3 direction{pressed(Keyboard::D) - pressed(Keyboard::Q), 0, pressed(Keyboard::S) - pressed(Keyboard::Z)};
			if (direction != Vector3{})
			{
				direction = direction.normalized() * Vector3{WalkSpeed, WalkSpeed, WalkSpeed};
			}
			const bool grounded = _physics->isGrounded();
			direction.y = grounded ? 0 : _physics->velocity().y;
			if (_jumpPending && grounded)
			{
				direction.y = JumpSpeed;
			}
			_jumpPending = false;
			_physics->setVelocity(direction);
			_simulationTime += FixedTick;
			UpdateContext fixed{_simulationTime, FixedTick, profiler};
			_engine.updateState(fixed);
			if (_player->transform().position().y < -8)
			{
				_player->transform().place(Spawn);
				_physics->setVelocity({});
			}
			_playerRenderer->setColor(_physics->isGrounded() ? RGB{0.12f, 0.84f, 0.24f} : RGB{0.05f, 0.4f, 1});
		}

	protected:
		void _updateState(UpdateContext &context, DeviceContext &device) override
		{
			const bool space = device.keyboard[Keyboard::Space] == InputState::Down;
			const bool toggle = device.keyboard[Keyboard::F] == InputState::Down;
			_jumpPending = _jumpPending || (space && !_previousSpace);
			if (toggle && !_previousF)
			{
				_firstPerson = !_firstPerson;
				if (_firstPerson)
				{
					_playerRenderer->deactivate();
				}
				else
				{
					_playerRenderer->activate();
				}
			}
			_previousSpace = space;
			_previousF = toggle;
			_accumulator += (std::min)(context.deltaTime, std::chrono::duration_cast<Clock::duration>(MaximumFrame));
			while (_accumulator >= FixedTick)
			{
				tick(device.keyboard, context.profiler);
				_accumulator -= FixedTick;
			}
			camera();
		}

	public:
		explicit TraversalShowcase(Widget *parent) :
			Widget("Traversal showcase", parent),
			_viewport("World", this, EngineWidget::Type::Render | EngineWidget::Type::Draw)
		{
			_engine.addSystem<PhysicsSystem3D>();
			auto &cameraComponent = _camera.addComponent<CameraComponent3D>();
			cameraComponent.setPerspective(0.95f, static_cast<float>(Resolution.x) / Resolution.y, 0.1f, 80);
			_engine.addEntity(&_camera);
			auto &view = _engine.addView("main", &cameraComponent, Resolution);
			view.setBackgroundColor({0.06f, 0.09f, 0.14f});
			view.ambientLight().setColor({1, 1, 1});
			view.ambientLight().setIntensity(0.45f);
			const Vector3 sun{-5, 10, 8};
			_light.transform().place(sun);
			_light.transform().setRotation(Quaternion::lookAt(sun, {}));
			auto &light = _light.addComponent<Light::Directional>();
			light.setColor({1, 1, 1});
			light.setIntensity(0.85f);
			_engine.addEntity(&_light);

			box("floor", {0, -0.25f, 0}, {26, 0.5f, 26});
			for (int i = 0; i < 5; ++i)
			{
				constexpr float angles[]{15, 30, 45, 50, 60};
				const float degrees = angles[i];
				const float radians = degrees * std::numbers::pi_v<float> / 180;
				const float centerY = 2 * std::sin(radians) - 0.1f * std::cos(radians);
				auto &ramp = box("ramp", {5, centerY, 8.0f - 3.5f * i}, {4, 0.2f, 2.5f}, {0.35f, 0.55f, 0.65f});
				ramp.transform().rotate({0, 0, degrees});
			}
			for (int i = 0; i < 6; ++i)
			{
				const float height = 0.25f * (i + 1);
				box("step", {-5, height / 2, -2.0f - 0.6f * i}, {2.5f, height, 0.6f}, {0.65f, 0.48f, 0.3f});
			}
			box("high obstacle", {-4, 0.4f, 4}, {1.5f, 0.8f, 2});
			box("low obstacle", {-7, 0.125f, 4}, {1.5f, 0.25f, 2});
			box("low ceiling", {-7, 1.9f, 4}, {3, 0.25f, 3});
			box("wall", {0, 1.5f, -9}, {4, 3, 0.5f});
			_player = &add("player", Spawn, Geometry::Primitives::capsule({}, 0.35f, 0.45f), {0.05f, 0.4f, 1});
			_physics = &_player->addComponent<PhysicsComponent3D>();
			_playerRenderer = _player->getComponent<ColorMesh3DRenderer>();
			_physics->setGravityEnabled(true);
			_physics->setStepHeight(0.35f);
			_physics->setMaxSlopeAngle(50);
			camera();
			setGeometry(parent->geometry());
			_viewport.setGeometry(geometry().atOrigin());
			_viewport.setEngine(&_engine);
			_viewport.activate();
			activate();
		}
	};
}

int main()
{
	try
	{
		spk::Application application;
		auto &window = application.createWindow("character movement", {.title = "Sparkle traversal | ZQSD / Space / F camera", .area = {.anchor = {100, 100}, .size = Resolution}});
		TraversalShowcase showcase(&window.root());
		return application.run();
	} catch (const std::exception &error)
	{
		std::cerr << "Traversal showcase failed: " << error.what() << '\n';
		return EXIT_FAILURE;
	}
}
