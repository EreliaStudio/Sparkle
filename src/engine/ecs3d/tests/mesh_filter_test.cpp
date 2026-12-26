#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <memory>
#include <type_traits>

#include "core/base/exception.hpp"
#include "engine/shadow_data/mesh_filter.hpp"
#include "core/geometry/geometric_mesh.hpp"
#include "core/geometry/mesh_filter.hpp"
#include "core/math/vector4.hpp"
#include "mesh_test_utils.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs3d/transform3d.hpp"

namespace
{
	using sparkle_test::makeShadowMesh;
	using sparkle_test::makeSourceMesh;
	using spk::Matrix4x4;
	using spk::Geometry::Mesh;
	using spk::ShadowMap::MeshFilter;

	static_assert(std::is_same_v<MeshFilter, spk::MeshFilter<Mesh>>);

	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	[[nodiscard]] Matrix4x4 invalidMatrix(float value, std::size_t column, std::size_t row)
	{
		auto matrix = Matrix4x4::identity();
		matrix[column][row] = value;
		return matrix;
	}
}

TEST(ShadowMapMeshFilterTest, DefaultAndEmptyBindRestoreIdentity)
{
	MeshFilter filter;
	EXPECT_TRUE(filter.instances().empty());
	EXPECT_EQ(filter.baseTransform(), Matrix4x4::identity());

	const auto mesh = makeShadowMesh();
	const auto base = Matrix4x4::translation(4.0f, 5.0f, 6.0f);
	filter.bind(mesh, base);
	ASSERT_EQ(filter.instances().size(), 1u);
	EXPECT_EQ(filter.instances()[0].localTransform, Matrix4x4::identity());
	EXPECT_EQ(filter.baseTransform(), base);

	filter.bind(MeshFilter::Collection{});
	EXPECT_TRUE(filter.instances().empty());
	EXPECT_EQ(filter.baseTransform(), Matrix4x4::identity());

	filter.bind(mesh, base);
	filter.bind(MeshFilter::Collection{}, base);
	EXPECT_TRUE(filter.instances().empty());
	EXPECT_EQ(filter.baseTransform(), Matrix4x4::identity());

	filter.bind(mesh, base);
	filter.unbind();
	EXPECT_TRUE(filter.instances().empty());
	EXPECT_EQ(filter.baseTransform(), Matrix4x4::identity());
}

TEST(ShadowMapMeshFilterTest, SharedMeshInstancesComposeEntityBaseAndLocalInThatOrder)
{
	auto shared = makeShadowMesh();
	const auto first = Matrix4x4::translation(1.0f, 0.0f, 0.0f);
	const auto second = Matrix4x4::translation(-3.0f, 0.0f, 0.0f);
	const auto base = Matrix4x4::scale(2.0f, 2.0f, 2.0f);
	MeshFilter filter;
	filter.bind(MeshFilter::Collection{{shared, first}, {shared, second}}, base);

	ASSERT_EQ(filter.instances().size(), 2u);
	EXPECT_EQ(std::addressof(filter.instances()[0].mesh.content()), std::addressof(filter.instances()[1].mesh.content()));
	EXPECT_EQ(filter.instances()[0].localTransform, first);
	EXPECT_EQ(filter.instances()[1].localTransform, second);

	spk::Entity3D entity("caster");
	entity.transform().place({10.0f, 0.0f, 0.0f});
	const auto p = spk::Vector4{0.0f, 0.0f, 0.0f, 1.0f};
	const auto firstWorld = (entity.transform().modelMatrix() * filter.baseTransform() * filter.instances()[0].localTransform) * p;
	const auto secondWorld = (entity.transform().modelMatrix() * filter.baseTransform() * filter.instances()[1].localTransform) * p;
	EXPECT_FLOAT_EQ(firstWorld.x, 12.0f);
	EXPECT_FLOAT_EQ(secondWorld.x, 4.0f);
	EXPECT_FLOAT_EQ(firstWorld.w, 1.0f);
}

TEST(ShadowMapMeshFilterTest, EachSuccessfulBindNotifiesExactlyOnceEvenWhenIdentical)
{
	MeshFilter filter;
	int notifications = 0;
	auto contract = filter.subscribeToEdition([&](const MeshFilter &modified) {
		EXPECT_EQ(&modified, &filter);
		++notifications;
	});
	const auto mesh = makeShadowMesh();
	const auto matrix = Matrix4x4::translation(2.0f, 0.0f, 0.0f);
	const MeshFilter::Collection collection{{mesh, Matrix4x4::identity()}, {mesh, matrix}};

	filter.bind(mesh);
	EXPECT_EQ(notifications, 1);
	filter.bind(mesh);
	EXPECT_EQ(notifications, 2);
	filter.bind(mesh, matrix);
	EXPECT_EQ(notifications, 3);
	filter.bind(collection, matrix);
	EXPECT_EQ(notifications, 4);
	filter.bind(collection, matrix);
	EXPECT_EQ(notifications, 5);
	filter.bind(collection);
	EXPECT_EQ(notifications, 6);
	EXPECT_EQ(filter.baseTransform(), Matrix4x4::identity());
	filter.unbind();
	EXPECT_EQ(notifications, 7);
	filter.unbind();
	EXPECT_EQ(notifications, 8);
	EXPECT_TRUE(contract.isValid());
}

TEST(ShadowMapMeshFilterTest, InvalidBaseAndInstanceMatricesLeaveBothFieldsAndNotificationsUntouched)
{
	MeshFilter filter;
	const auto mesh = makeShadowMesh();
	const auto base = Matrix4x4::translation(3.0f, 4.0f, 5.0f);
	const MeshFilter::Collection initial{{mesh, Matrix4x4::translation(1.0f, 2.0f, 3.0f)}};
	filter.bind(initial, base);
	int notifications = 0;
	auto contract = filter.subscribeToEdition([&](const MeshFilter &) {
		++notifications;
	});

	for (float invalid : {NaN, Infinity, -Infinity})
	{
		EXPECT_THROW(filter.bind(mesh, invalidMatrix(invalid, 3, 2)), spk::Exception);
		EXPECT_THROW(filter.bind(MeshFilter::Collection{{mesh, invalidMatrix(invalid, 1, 3)}}, base), spk::Exception);
		EXPECT_THROW(filter.bind(MeshFilter::Collection{}, invalidMatrix(invalid, 0, 0)), spk::Exception);
		EXPECT_EQ(filter.baseTransform(), base);
		ASSERT_EQ(filter.instances().size(), 1u);
		EXPECT_EQ(filter.instances()[0].localTransform, initial[0].localTransform);
		EXPECT_EQ(std::addressof(filter.instances()[0].mesh.content()), std::addressof(mesh.content()));
		EXPECT_EQ(notifications, 0);
	}
}

TEST(ShadowMapMeshFilterTest, OldCollectionsRemainReadableAfterReplacementAndSourcesDestruction)
{
	MeshFilter filter;
	MeshFilter::Collection snapshot;
	{
		const auto source = makeSourceMesh();
		const auto depth = Mesh::from(source, [](const spk::Texture3DVertex &v) {
			return v.position;
		});
		filter.bind(MeshFilter::Collection{{depth, Matrix4x4::translation(1.0f, 0.0f, 0.0f)}});
		snapshot = filter.instances();
	}
	ASSERT_EQ(snapshot.size(), 1u);
	EXPECT_EQ(snapshot[0].mesh.indexCount(), 6u);
	filter.bind(Mesh{});
	ASSERT_EQ(filter.instances().size(), 1u);
	EXPECT_TRUE(filter.instances()[0].mesh.empty());
	EXPECT_EQ(snapshot[0].mesh.indices()[1], 2u);
}

TEST(GenericMeshFilterTest, VisualMeshUsesSameInstanceAndBindingContractsWithoutShadowPolicy)
{
	using VisualFilter = spk::MeshFilter<spk::TextureMesh3D>;
	using Instance = VisualFilter::Instance;
	VisualFilter filter;
	const auto mesh = makeSourceMesh();
	const auto first = Matrix4x4::translation(1.0f, 0.0f, 0.0f);
	const auto second = Matrix4x4::translation(2.0f, 0.0f, 0.0f);
	const auto base = Matrix4x4::scale(3.0f, 3.0f, 3.0f);
	const VisualFilter::Collection collection{Instance{mesh, first}, Instance{mesh, second}};

	int notifications = 0;
	auto contract = filter.subscribeToEdition([&](const VisualFilter &modified) {
		EXPECT_EQ(&modified, &filter);
		++notifications;
	});

	filter.bind(collection, base);
	ASSERT_EQ(filter.instances().size(), 2u);
	EXPECT_EQ(filter.baseTransform(), base);
	EXPECT_EQ(filter.instances()[0].localTransform, first);
	EXPECT_EQ(filter.instances()[1].localTransform, second);
	EXPECT_EQ(&filter.instances()[0].mesh.content(), &filter.instances()[1].mesh.content());
	EXPECT_EQ(notifications, 1);

	const auto previous = filter.instances();
	EXPECT_THROW(filter.bind(collection, invalidMatrix(NaN, 0, 3)), spk::Exception);
	EXPECT_EQ(filter.baseTransform(), base);
	EXPECT_EQ(filter.instances().size(), 2u);
	EXPECT_EQ(notifications, 1);
	EXPECT_EQ(previous[0].mesh.indexCount(), 6u);

	filter.bind(collection);
	EXPECT_EQ(filter.baseTransform(), Matrix4x4::identity());
	EXPECT_EQ(notifications, 2);
	filter.unbind();
	EXPECT_TRUE(filter.instances().empty());
	EXPECT_EQ(filter.baseTransform(), Matrix4x4::identity());
	EXPECT_EQ(notifications, 3);
	EXPECT_EQ(previous[1].mesh.indexCount(), 6u);
	EXPECT_TRUE(contract.isValid());
}
