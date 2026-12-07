#include <gtest/gtest.h>

#include "collision/mesh_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_system3d.hpp"
#include "geometry/primitive_mesh.hpp"
#include "system/services.hpp"

TEST(PenetrationIntegrationTest, SurfaceIntersectionDoesNotProvideVolumetricCorrection)
{
	spk::EngineHeadless engine;
	spk::Entity3D first("first"), second("second");
	auto &a = first.addComponent<spk::MeshCollider>();
	auto &b = second.addComponent<spk::MeshCollider>();
	a.bind(spk::Geometry::Primitives::cube({}, 1));
	b.bind(spk::Geometry::Primitives::cube({}, 1));
	first.addComponent<spk::PhysicsComponent3D>();
	second.addComponent<spk::PhysicsComponent3D>();
	second.transform().place({0.75f, 0, 0});
	engine.addEntity(&first);
	engine.addEntity(&second);
	engine.addSystem<spk::PhysicsSystem3D>();
	EXPECT_TRUE(spk::services(&engine)->intersection->intersects(a, b));
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);
	EXPECT_EQ(a.penetrationCount(), 0u);
	EXPECT_EQ(b.penetrationCount(), 0u);
}
