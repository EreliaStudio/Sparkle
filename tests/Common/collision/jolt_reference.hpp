#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>

#include <optional>
#include <stdexcept>
#include <vector>
#include "capsule_terrain_fixture.hpp"

namespace sparkle_test::jolt_reference
{
	// One world at a time; the Jolt factory must outlive all Jolt objects.
	struct Runtime
	{
		Runtime()
		{
			JPH::RegisterDefaultAllocator();
			JPH::Factory::sInstance = new JPH::Factory();
			JPH::RegisterTypes();
		}
		~Runtime()
		{
			JPH::UnregisterTypes();
			delete JPH::Factory::sInstance;
			JPH::Factory::sInstance = nullptr;
		}
		Runtime(const Runtime &) = delete;
		Runtime &operator=(const Runtime &) = delete;
	};

	class Layers final : public JPH::BroadPhaseLayerInterface
	{
	public:
		JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
		JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override
		{
			return JPH::BroadPhaseLayer(static_cast<JPH::uint8>(layer));
		}
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
		const char *GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override
		{
			return layer == JPH::BroadPhaseLayer(0) ? "static" : "moving";
		}
#endif
	};

	class BroadFilter final : public JPH::ObjectVsBroadPhaseLayerFilter
	{
	public:
		bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer other) const override
		{
			return layer != 0 || other != JPH::BroadPhaseLayer(0);
		}
	};

	class PairFilter final : public JPH::ObjectLayerPairFilter
	{
	public:
		bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override
		{
			return a != 0 || b != 0;
		}
	};

	inline JPH::Vec3 vector(spk::Vector3 v) { return {v.x, v.y, v.z}; }
	inline JPH::RVec3 position(spk::Vector3 v) { return {v.x, v.y, v.z}; }
	template <typename T>
	spk::Vector3 fromJolt(const T &v)
	{
		return {static_cast<float>(v.GetX()), static_cast<float>(v.GetY()), static_cast<float>(v.GetZ())};
	}

	// Exact union of the three rectangular parts of the baked U-shaped probe.
	// Call only while a World owns the Jolt runtime.
	inline JPH::Shape::ShapeResult forkCompound()
	{
		JPH::StaticCompoundShapeSettings settings;
		settings.AddShape({0.5f, 0.5f, 2.5f}, JPH::Quat::sIdentity(), new JPH::BoxShape({0.5f, 0.5f, 2.5f}, 0.f));
		settings.AddShape({2.f, 0.5f, 0.5f}, JPH::Quat::sIdentity(), new JPH::BoxShape({1.f, 0.5f, 0.5f}, 0.f));
		settings.AddShape({2.f, 0.5f, 4.5f}, JPH::Quat::sIdentity(), new JPH::BoxShape({1.f, 0.5f, 0.5f}, 0.f));
		return settings.Create();
	}

	class World
	{
		Runtime _runtime;
		Layers _layers;
		BroadFilter _broadFilter;
		PairFilter _pairFilter;
		JPH::TempAllocatorImpl _allocator{64 * 1024 * 1024};
		JPH::JobSystemSingleThreaded _jobs{JPH::cMaxPhysicsJobs};
		JPH::PhysicsSystem _system;
		std::vector<JPH::BodyID> _bodies;

		JPH::BodyID add(const JPH::BodyCreationSettings &settings, JPH::EActivation activation)
		{
			auto &bodies = _system.GetBodyInterface();
			auto *body = bodies.CreateBody(settings);
			if (!body)
				throw std::runtime_error("Jolt body capacity exceeded");
			const auto id = body->GetID();
			_bodies.push_back(id);
			bodies.AddBody(id, activation);
			return id;
		}

	public:
		World()
		{
			_system.Init(8192, 0, 65536, 65536, _layers, _broadFilter, _pairFilter);
			_system.SetGravity(JPH::Vec3::sZero());
		}
		~World()
		{
			auto &bodies = _system.GetBodyInterface();
			for (const auto id : _bodies)
			{
				bodies.RemoveBody(id);
				bodies.DestroyBody(id);
			}
		}

		void mesh(const spk::Geometry::Mesh &mesh, spk::Vector3 offset)
		{
			JPH::VertexList vertices;
			JPH::IndexedTriangleList triangles;
			vertices.reserve(mesh.vertexCount());
			triangles.reserve(mesh.indexCount() / 3);
			for (const auto &v : mesh.vertices())
				vertices.emplace_back(v.x, v.y, v.z);
			const auto indices = mesh.indices();
			for (std::size_t i = 0; i < indices.size(); i += 3)
				triangles.emplace_back(indices[i], indices[i + 1], indices[i + 2], 0);
			JPH::MeshShapeSettings settings(std::move(vertices), std::move(triangles));
			const auto shape = settings.Create();
			if (shape.HasError())
				throw std::runtime_error(shape.GetError().c_str());
			JPH::BodyCreationSettings body(shape.Get().GetPtr(), position(offset), JPH::Quat::sIdentity(), JPH::EMotionType::Static, 0);
			body.mFriction = 0;
			body.mRestitution = 0;
			add(body, JPH::EActivation::DontActivate);
		}

		JPH::BodyID capsule(spk::Vector3 center, float radius, float halfSegmentLength)
		{
			JPH::RefConst<JPH::Shape> shape = new JPH::CapsuleShape(halfSegmentLength, radius);
			JPH::BodyCreationSettings body(shape.GetPtr(), position(center), JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, 1);
			body.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX | JPH::EAllowedDOFs::TranslationY | JPH::EAllowedDOFs::TranslationZ;
			body.mMotionQuality = JPH::EMotionQuality::LinearCast;
			body.mGravityFactor = 0;
			body.mLinearDamping = 0;
			body.mFriction = 0;
			body.mRestitution = 0;
			body.mAllowSleeping = false;
			return add(body, JPH::EActivation::Activate);
		}

		// Query only: no dynamic body, contact solver, or simulation update.
		[[nodiscard]] std::optional<double> castShape(const JPH::Shape &shape, spk::Vector3 start, spk::Vector3 displacement) const
		{
			const auto cast = JPH::RShapeCast::sFromWorldTransform(&shape, JPH::Vec3::sReplicate(1), JPH::RMat44::sTranslation(position(start)), vector(displacement));
			JPH::ShapeCastSettings settings;
			settings.SetBackFaceMode(JPH::EBackFaceMode::CollideWithBackFaces);
			settings.mUseShrunkenShapeAndConvexRadius = false;
			JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
			_system.GetNarrowPhaseQuery().CastShape(cast, settings, position(start), collector);
			if (!collector.HadHit())
			{
				return std::nullopt;
			}
			return collector.mHit.mFraction;
		}

		void optimize() { _system.OptimizeBroadPhase(); }

		void reset(JPH::BodyID id, spk::Vector3 center, spk::Vector3 velocity)
		{
			auto &bodies = _system.GetBodyInterface();
			bodies.SetPositionAndRotation(id, position(center), JPH::Quat::sIdentity(), JPH::EActivation::Activate);
			bodies.SetLinearAndAngularVelocity(id, vector(velocity), JPH::Vec3::sZero());
		}

		spk::Vector3 center(JPH::BodyID id) const
		{
			return fromJolt(_system.GetBodyInterface().GetPosition(id));
		}

		spk::Vector3 velocity(JPH::BodyID id) const
		{
			return fromJolt(_system.GetBodyInterface().GetLinearVelocity(id));
		}

		void step(float delta)
		{
			if (_system.Update(delta, 1, &_allocator, &_jobs) != JPH::EPhysicsUpdateError::None)
				throw std::runtime_error("Jolt update reported an error");
		}
	};
}
