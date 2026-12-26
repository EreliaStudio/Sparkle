#include <gtest/gtest.h>

#include "../../../../tests/common/collision/mesh_fixtures.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"

TEST(ContactMathTest, MeshPairsAreSymmetricAndContainmentIsNotSolidOverlap)
{
	spk::Simulation engine;
	spk::Entity3D first("first"), second("second");
	auto &a = first.addComponent<spk::MeshCollider>();
	auto &b = second.addComponent<spk::MeshCollider>();
	engine.addEntity(&first);
	engine.addEntity(&second);
	const auto query = spk::services(&engine)->intersection;
	const spk::Geometry::Mesh meshes[] = {sparkle_test::collision::Box{}, sparkle_test::collision::Sphere{}, sparkle_test::collision::Capsule{}};
	for (const auto &mesh : meshes)
	{
		a.bind(mesh);
		b.bind(mesh);
		second.transform().place({});
		EXPECT_TRUE(query->intersects(a, b));
		second.transform().place({10, 0, 0});
		EXPECT_FALSE(query->intersects(a, b));
		EXPECT_FALSE(query->intersects(b, a));
		second.transform().place({});
		b.bind(spk::Geometry::Primitives::cube({}, 10));
		EXPECT_FALSE(query->intersects(a, b));
		EXPECT_FALSE(query->intersects(b, a));
	}
}
