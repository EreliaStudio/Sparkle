#include <gtest/gtest.h>

#include <chrono>
#include <iostream>
#include <memory>
#include <vector>

#include "collision/collider.hpp"
#include "engine/engine_headless.hpp"

namespace
{
	class BenchmarkCollider final : public spk::Collider
	{
	private:
		spk::Geometry::AxisAlignedBox _bounds{{0, 0, 0}, {1, 1, 1}};

	public:
		[[nodiscard]] spk::Geometry::AxisAlignedBox _computeBoundingBox() const override
		{
			return _bounds;
		}
	};
}

TEST(ColliderLifecycleBenchmark, ContextTransferOfPopulatedHierarchy)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D parent("parent");
	constexpr std::size_t count = 2000;
	std::vector<std::unique_ptr<spk::Entity3D>> entities;
	entities.reserve(count);
	for (std::size_t i = 0; i < count; ++i)
	{
		auto entity = std::make_unique<spk::Entity3D>("child", &parent);
		entity->addComponent<BenchmarkCollider>();
		entities.push_back(std::move(entity));
	}

	using Clock = std::chrono::steady_clock;
	const auto measure = [](const char *name, auto &&action) {
		const auto start = Clock::now();
		action();
		const double milliseconds = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
		std::cout << "[Collider lifecycle] " << name << " | ms=" << milliseconds << '\n';
		// Initial uncalibrated cross-platform ceiling; includes ECS contracts,
		// registry changes, transform notifications, and BVH maintenance.
		EXPECT_LT(milliseconds, 500.0) << name;
	};
	measure("registration", [&]() {
		first.addEntity(&parent);
	});
	EXPECT_EQ(first.registeredColliderCount(), count);
	measure("transfer", [&]() {
		second.addEntity(&parent);
	});
	EXPECT_EQ(first.registeredColliderCount(), 0u);
	EXPECT_EQ(second.registeredColliderCount(), count);
	measure("removal", [&]() {
		second.removeEntity(&parent);
	});
	EXPECT_EQ(second.registeredColliderCount(), 0u);
}
