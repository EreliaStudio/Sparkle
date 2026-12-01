#include <gtest/gtest.h>

#include <chrono>
#include <iostream>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/sphere_collider.hpp"

namespace
{
	template <typename TCollider, typename TEdit>
	void measureBounds(const char *name, TEdit edit)
	{
		spk::Entity3D entity("benchmark entity");
		auto &collider = entity.addComponent<TCollider>();
		entity.transform().rescale({2, 3, 4});
		entity.transform().setEulerRotation({17, 31, 53});
		constexpr int count = 100000;
		double checksum = 0;
		const auto start = std::chrono::steady_clock::now();
		for (int i = 0; i < count; ++i)
		{
			edit(collider, i);
			checksum += collider.boundingBox().maximum.x;
		}
		const double elapsed = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
		std::cout << "[Primitive collider] " << name << " | ns/op=" << elapsed / count << " | checksum=" << checksum << '\n';
		EXPECT_GT(checksum, 0);
		EXPECT_TRUE(collider.boundingBox().isValid());
	}
}

TEST(PrimitiveColliderBenchmark, RecomputeWorldBounds)
{
	measureBounds<spk::BoxCollider>("box", [](spk::BoxCollider &collider, int i) {
		collider.setSize({1.0f + static_cast<float>(i % 7), 2, 3});
	});
	measureBounds<spk::SphereCollider>("sphere", [](spk::SphereCollider &collider, int i) {
		collider.setRadius(1.0f + static_cast<float>(i % 7));
	});
	measureBounds<spk::CapsuleCollider>("capsule", [](spk::CapsuleCollider &collider, int i) {
		collider.setHalfSegmentLength(1.0f + static_cast<float>(i % 7));
	});
}
