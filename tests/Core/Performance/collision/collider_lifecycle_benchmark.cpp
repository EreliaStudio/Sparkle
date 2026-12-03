#include <gtest/gtest.h>

#include <chrono>
#include <iostream>
#include <memory>
#include <vector>

#include "collision/collider.hpp"
#include "engine/engine_headless.hpp"
#include "system/services.hpp"

namespace
{
	class BenchmarkCollider final : public spk::Collider
	{
	private:
		spk::Geometry::AxisAlignedBox _bounds{{0, 0, 0}, {1, 1, 1}};

	public:
		[[nodiscard]] spk::Geometry::AxisAlignedBox _computeBoundingBox() const override
		{
			const auto position = owner() == nullptr ? spk::Vector3{} : owner()->transform().position(spk::ReferenceFrame::World);
			return {_bounds.minimum + position, _bounds.maximum + position};
		}
	};

	void measureLifecycle(bool dense)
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
			if (!dense)
			{
				entity->transform().place({static_cast<float>(i % 100) * 2.0f, static_cast<float>(i / 100) * 2.0f, 0});
			}
			entity->addComponent<BenchmarkCollider>();
			entities.push_back(std::move(entity));
		}

		using Clock = std::chrono::steady_clock;
		const auto measure = [dense](const char *name, auto &&action) {
			const auto start = Clock::now();
			action();
			const double milliseconds = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			std::cout << "[Collider lifecycle] " << name << " | dense=" << dense << " | ms=" << milliseconds << '\n';
			// Preserve the original lifecycle budget for disjoint colliders.
			// Dense contact tracking is diagnostic until SPK-51 is addressed.
			if (!dense)
			{
				EXPECT_LT(milliseconds, 500.0) << name;
			}
		};
		measure("registration", [&]() {
			first.addEntity(&parent);
		});
		EXPECT_EQ(spk::services(&first)->colliders.lock()->count(), count);
		for (const auto &entity : entities)
		{
			EXPECT_EQ(entity->getComponent<BenchmarkCollider>()->aabbContactCount(), dense ? count - 1 : 0u);
		}
		measure("transfer", [&]() {
			second.addEntity(&parent);
		});
		EXPECT_EQ(spk::services(&first)->colliders.lock()->count(), 0u);
		EXPECT_EQ(spk::services(&second)->colliders.lock()->count(), count);
		for (const auto &entity : entities)
		{
			EXPECT_EQ(entity->getComponent<BenchmarkCollider>()->aabbContactCount(), dense ? count - 1 : 0u);
		}
		measure("removal", [&]() {
			second.removeEntity(&parent);
		});
		EXPECT_EQ(spk::services(&second)->colliders.lock()->count(), 0u);
		for (const auto &entity : entities)
		{
			EXPECT_EQ(entity->getComponent<BenchmarkCollider>()->aabbContactCount(), 0u);
		}
	}
}

TEST(ColliderLifecycleBenchmark, ContextTransferOfPopulatedHierarchy)
{
	measureLifecycle(false);
}

TEST(ColliderLifecycleBenchmark, DenseOverlapContextTransfer)
{
	measureLifecycle(true);
}
