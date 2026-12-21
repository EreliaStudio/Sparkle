#include <gtest/gtest.h>

#include <limits>

#include "simulation/collision/penetration_solver.hpp"

namespace
{
	using namespace spk;
	using Collision::PenetrationSolver;
	using ShapeCasting::Point;

	CollisionHit overlap()
	{
		CollisionHit hit{};
		hit.normal = Point{-2, 0, 0};
		hit.penetrationDepth = 0.4;
		return hit;
	}

	TEST(PenetrationSolverTest, SharesCorrectionBetweenTwoPhysicalBodies)
	{
		const auto result = PenetrationSolver::solve(overlap(), true, true);
		ASSERT_TRUE(result);
		EXPECT_EQ(result->self, Point(-0.2, 0, 0));
		EXPECT_EQ(result->other, Point(0.2, 0, 0));
	}

	TEST(PenetrationSolverTest, CorrectsOnlyTheMovableBody)
	{
		const auto first = PenetrationSolver::solve(overlap(), true, false);
		ASSERT_TRUE(first);
		EXPECT_EQ(first->self, Point(-0.4, 0, 0));
		EXPECT_EQ(first->other, Point{});
		const auto second = PenetrationSolver::solve(overlap(), false, true);
		ASSERT_TRUE(second);
		EXPECT_EQ(second->self, Point{});
		EXPECT_EQ(second->other, Point(0.4, 0, 0));
		EXPECT_FALSE(PenetrationSolver::solve(overlap(), false, false));
	}

	TEST(PenetrationSolverTest, RejectsContactSurfaceAndInvalidGeometry)
	{
		auto hit = overlap();
		hit.penetrationDepth = Collision::Constants::ContactTolerance;
		EXPECT_FALSE(PenetrationSolver::solve(hit, true, true));
		hit = overlap();
		hit.surfaceOnly = true;
		EXPECT_FALSE(PenetrationSolver::solve(hit, true, true));
		hit = overlap();
		hit.normal.reset();
		EXPECT_FALSE(PenetrationSolver::solve(hit, true, true));
		hit.normal = Point{};
		EXPECT_FALSE(PenetrationSolver::solve(hit, true, true));
		hit.normal = Point{1, 0, 0};
		hit.penetrationDepth = std::numeric_limits<double>::infinity();
		EXPECT_FALSE(PenetrationSolver::solve(hit, true, true));
		hit.penetrationDepth.reset();
		EXPECT_FALSE(PenetrationSolver::solve(hit, true, true));
	}

	TEST(PenetrationSolverTest, ReciprocalNormalSwapsCorrections)
	{
		auto hit = overlap();
		const auto first = PenetrationSolver::solve(hit, true, false);
		ASSERT_TRUE(first);
		hit.normal = -*hit.normal;
		const auto reverse = PenetrationSolver::solve(hit, false, true);
		ASSERT_TRUE(reverse);
		EXPECT_EQ(first->self, reverse->other);
		EXPECT_EQ(first->other, reverse->self);
	}
}
