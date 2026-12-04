#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <stdexcept>
#include <vector>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"

namespace
{
	using spk::Vector3;

	enum class Kind
	{
		Box,
		Sphere,
		Capsule
	};

	struct Primitive
	{
		Kind kind;
		Vector3 coreHalfExtent;
		float radius;
	};

	const std::array Primitives{
		Primitive{Kind::Box, {0.5f, 0.75f, 1}, 0},
		Primitive{Kind::Sphere, {0, 0, 0}, 0.5f},
		Primitive{Kind::Capsule, {0, 0.75f, 0}, 0.375f},
	};

	spk::Collider &attach(spk::Entity3D &entity, const Primitive &primitive)
	{
		switch (primitive.kind)
		{
		case Kind::Box:
		{
			auto &collider = entity.addComponent<spk::BoxCollider>();
			collider.setSize(primitive.coreHalfExtent * Vector3{2.0f, 2.0f, 2.0f});
			return collider;
		}
		case Kind::Sphere:
		{
			auto &collider = entity.addComponent<spk::SphereCollider>();
			collider.setRadius(primitive.radius);
			return collider;
		}
		case Kind::Capsule:
		{
			auto &collider = entity.addComponent<spk::CapsuleCollider>();
			collider.setRadius(primitive.radius);
			collider.setHalfSegmentLength(primitive.coreHalfExtent.y);
			return collider;
		}
		}
		throw std::logic_error("Unknown primitive");
	}

	double gapSquared(const Primitive &a, const Primitive &b, const Vector3 &offset)
	{
		double result = 0;
		for (std::size_t axis = 0; axis < 3; ++axis)
		{
			const double gap = (std::max)(0.0, std::abs(static_cast<double>(offset.data[axis])) - a.coreHalfExtent.data[axis] - b.coreHalfExtent.data[axis]);
			result += gap * gap;
		}
		return result;
	}

	bool expectedContact(const Primitive &a, const Primitive &b, const Vector3 &offset)
	{
		const double radius = static_cast<double>(a.radius) + b.radius;
		return gapSquared(a, b, offset) <= radius * radius;
	}

	bool expectedBroad(const Primitive &a, const Primitive &b, const Vector3 &offset)
	{
		const float radius = a.radius + b.radius;
		for (std::size_t axis = 0; axis < 3; ++axis)
		{
			if (std::abs(offset.data[axis]) > a.coreHalfExtent.data[axis] + b.coreHalfExtent.data[axis] + radius)
			{
				return false;
			}
		}
		return true;
	}

	struct Events
	{
		std::size_t broadEnter = 0;
		std::size_t broadExit = 0;
		std::size_t exactEnter = 0;
		std::size_t exactExit = 0;
		std::size_t penetrationEnter = 0;
		std::size_t penetrationExit = 0;
		bool operator==(const Events &) const = default;
	};

	void subscribe(spk::Collider &self, spk::Collider &other, Events &events, std::vector<spk::Collider::ContactContract> &contracts)
	{
		const auto callback = [self = &self, other = &other](std::size_t &counter) {
			return [self, other, &counter](const spk::AABBHit &hit) {
				EXPECT_EQ(hit.self.collider, self);
				EXPECT_EQ(hit.other.collider, other);
				++counter;
			};
		};
		contracts.push_back(self.OnAABBIntersect().subscribe(spk::Collision::Status::Entry, callback(events.broadEnter)));
		contracts.push_back(self.OnAABBIntersect().subscribe(spk::Collision::Status::Exit, callback(events.broadExit)));
		contracts.push_back(self.OnContact().subscribe(spk::Collision::Status::Entry, callback(events.exactEnter)));
		contracts.push_back(self.OnContact().subscribe(spk::Collision::Status::Exit, callback(events.exactExit)));
		contracts.push_back(self.OnPenetration().subscribe(spk::Collision::Status::Entry, callback(events.penetrationEnter)));
		contracts.push_back(self.OnPenetration().subscribe(spk::Collision::Status::Exit, callback(events.penetrationExit)));
	}

	void exercise(const Primitive &first, const Primitive &second, const std::vector<Vector3> &offsets)
	{
		spk::EngineHeadless engine;
		spk::Entity3D left("left");
		spk::Entity3D right("right");
		right.transform().place({8, 8, 8});
		auto &a = attach(left, first);
		auto &b = attach(right, second);
		Events actualA, actualB, expected;
		std::vector<spk::Collider::ContactContract> contracts;
		subscribe(a, b, actualA, contracts);
		subscribe(b, a, actualB, contracts);
		engine.addEntity(&left);
		engine.addEntity(&right);
		bool previousBroad = false;
		bool previousExact = false;
		bool previousPenetration = false;
		for (const auto &offset : offsets)
		{
			SCOPED_TRACE(::testing::Message() << "pair=" << static_cast<int>(first.kind) << "," << static_cast<int>(second.kind) << " offset=" << offset.x << "," << offset.y << "," << offset.z);
			const bool broad = expectedBroad(first, second, offset);
			const bool exact = expectedContact(first, second, offset);
			const double radius = static_cast<double>(first.radius) + second.radius;
			const bool overlapX = std::abs(offset.x) < first.coreHalfExtent.x + second.coreHalfExtent.x;
			const bool overlapY = std::abs(offset.y) < first.coreHalfExtent.y + second.coreHalfExtent.y;
			const bool overlapZ = std::abs(offset.z) < first.coreHalfExtent.z + second.coreHalfExtent.z;
			const bool coresOverlap = overlapX && overlapY && overlapZ;
			const bool penetration = exact && (radius > 0 ? gapSquared(first, second, offset) < radius * radius : coresOverlap);
			const bool touching = exact && !penetration;
			expected.broadEnter += broad && !previousBroad;
			expected.broadExit += !broad && previousBroad;
			expected.exactEnter += touching && !previousExact;
			expected.exactExit += !touching && previousExact;
			expected.penetrationEnter += penetration && !previousPenetration;
			expected.penetrationExit += !penetration && previousPenetration;
			right.transform().place(offset);
			EXPECT_EQ(a.aabbContactCount(), static_cast<std::size_t>(broad));
			EXPECT_EQ(b.aabbContactCount(), static_cast<std::size_t>(broad));
			EXPECT_EQ(a.collisionContactCount(), static_cast<std::size_t>(exact));
			EXPECT_EQ(b.collisionContactCount(), static_cast<std::size_t>(exact));
			EXPECT_EQ(a.contactCount(), static_cast<std::size_t>(touching));
			EXPECT_EQ(a.penetrationCount(), static_cast<std::size_t>(penetration));
			EXPECT_EQ(a.unclassifiedCollisionCount(), 0u);
			EXPECT_EQ(actualA, expected);
			EXPECT_EQ(actualB, expected);
			previousBroad = broad;
			previousExact = touching;
			previousPenetration = penetration;
		}
	}
}

TEST(ContactMathTest, AllOrderedPrimitivePairsAndAnalyticTangency)
{
	for (const auto &a : Primitives)
	{
		for (const auto &b : Primitives)
		{
			const float x = a.coreHalfExtent.x + b.coreHalfExtent.x + a.radius + b.radius;
			const float y = a.coreHalfExtent.y + b.coreHalfExtent.y + a.radius + b.radius;
			const float z = a.coreHalfExtent.z + b.coreHalfExtent.z + a.radius + b.radius;
			const std::vector<Vector3> offsets{
				{8, 8, 8},
				{x + 0.0625f, 0, 0},
				{x, 0, 0},
				{x - 0.0625f, 0, 0},
				{0, 0, 0},
				{0, y, 0},
				{0, y + 0.0625f, 0},
				{0, 0, -z},
				{0, 0, -z - 0.0625f},
				{x, y, z},
				{0, 0, 0},
				{0, 0, 0},
				{8, 8, 8}};
			exercise(a, b, offsets);
		}
	}
}

TEST(ContactMathTest, SeededPrimitivePairsAgainstDistanceOracle)
{
	std::mt19937 random(0x5EEDCAFEu);
	std::vector<Vector3> offsets;
	for (std::size_t i = 0; i < 512; ++i)
	{
		const auto coordinate = [&] {
			return static_cast<float>(static_cast<int>(random() % 129) - 64) / 32.0f;
		};
		offsets.push_back({coordinate(), coordinate(), coordinate()});
	}
	offsets.push_back({8, 8, 8});
	for (const auto &a : Primitives)
	{
		for (const auto &b : Primitives)
		{
			exercise(a, b, offsets);
		}
	}
}
