#include <gtest/gtest.h>

#include <chrono>
#include <iostream>

#include "collision/box_collider.hpp"
#include "collision/composite_collider.hpp"
#include "engine/engine_headless.hpp"

namespace
{
	template <typename TOperation>
	void measure(const char *name, std::size_t count, TOperation operation)
	{
		constexpr int iterations = 1000;
		double checksum = 0;
		const auto start = std::chrono::steady_clock::now();
		for (int i = 0; i < iterations; ++i)
		{
			checksum += operation(i);
		}
		const auto elapsed = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
		std::cout << "[Composite collider] " << name << " children=" << count << " ns/op=" << elapsed / iterations << " checksum=" << checksum << '\n';
		EXPECT_GT(checksum, 0);
	}
}

TEST(CompositeColliderBenchmark, ChildCountScaling)
{
	using Composite = spk::CompositeCollider;
	for (std::size_t count : {1u, 4u, 8u, 16u, 32u, 64u, 128u, 256u})
	{
		std::vector<Composite::Child> children(count);
		for (std::size_t i = 0; i < count; ++i)
		{
			children[i].localTransform = spk::Matrix4x4::translation({static_cast<float>(i), 0, 0});
		}
		measure("construct and bounds", count, [&](int) {
			Composite detached;
			detached.setChildren(children);
			return detached.boundingBox().maximum.x;
		});
		spk::EngineHeadless engine;
		spk::Entity3D entity("composite");
		auto &composite = entity.addComponent<Composite>();
		composite.setChildren(children);
		engine.addEntity(&entity);
		measure("cached bounds", count, [&](int) {
			return composite.boundingBox().maximum.x;
		});
		measure("child transform and BVH update", count, [&](int i) {
			auto child = composite.children().back();
			child.localTransform = spk::Matrix4x4::translation({static_cast<float>(count + i % 2), 0, 0});
			composite.setChild(count - 1, child);
			return composite.boundingBox().maximum.x;
		});
		measure("insert/remove", count, [&](int) {
			composite.addChild({Composite::Box{}});
			composite.removeChild(count);
			return composite.boundingBox().maximum.x;
		});
		measure("parent transform and BVH update", count, [&](int i) {
			entity.transform().place({static_cast<float>(i % 2), 0, 0});
			return composite.boundingBox().maximum.x;
		});
		measure("no-op edit", count, [&](int) {
			composite.setChild(0, composite.children()[0]);
			return composite.boundingBox().maximum.x;
		});
		const spk::Geometry::AxisAlignedBox region{{-10, -10, -10}, {1000, 10, 10}};
		measure("composite query", count, [&](int) {
			std::size_t hits = 0;
			engine.queryColliders(region, [&](const spk::Collider &) {
				++hits;
				return true;
			});
			return hits;
		});
		engine.removeEntity(&entity);
		spk::Entity3D independent("independent");
		for (std::size_t i = 0; i < count; ++i)
		{
			auto &box = independent.addComponent<spk::BoxCollider>();
			box.setCenter({static_cast<float>(i), 0, 0});
		}
		engine.addEntity(&independent);
		measure("independent query", count, [&](int) {
			std::size_t hits = 0;
			engine.queryColliders(region, [&](const spk::Collider &) {
				++hits;
				return true;
			});
			return hits;
		});
		measure("independent parent transform", count, [&](int i) {
			independent.transform().place({static_cast<float>(i % 2), 0, 0});
			return engine.registeredColliderCount();
		});
		std::cout << "[Composite collider] object+child payload bytes=" << sizeof(Composite) + count * sizeof(Composite::Child)
				  << " independent collider payload bytes=" << count * sizeof(spk::BoxCollider) << '\n';
	}
}
