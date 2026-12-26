#include <gtest/gtest.h>

#include <type_traits>
#include <utility>
#include <vector>

#include "engine/rendering/engine_view.hpp"
#include "engine/rendering/3d/rendering_component.hpp"
#include "engine/shadow_data/contributor.hpp"
#include "engine/shadow_data/mesh_filter.hpp"
#include "core/geometry/geometric_mesh.hpp"
#include "core/geometry/texture_mesh_3d.hpp"
#include "core/math/vector4.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs/registry.hpp"
#include "engine/ecs/simulation.hpp"
#include "engine/ecs3d/transform3d.hpp"

namespace
{
	using spk::Geometry::Mesh;
	using spk::ShadowMap::Contributor;
	using spk::ShadowMap::Mode;

	[[nodiscard]] spk::TextureMesh3D makeSourceMesh()
	{
		spk::TextureMesh3D::Builder builder;
		const auto a = builder.addVertex({{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}});
		const auto b = builder.addVertex({{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}});
		const auto c = builder.addVertex({{1.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}});
		const auto d = builder.addVertex({{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}});
		builder.addTriangle(a, c, b);
		builder.addTriangle(a, d, c);
		return std::move(builder).build();
	}

	[[nodiscard]] Mesh makeShadowMesh()
	{
		const auto source = makeSourceMesh();
		return Mesh::from(source, [](const spk::Texture3DVertex &vertex) {
			return vertex.position;
		});
	}
}

TEST(ShadowMapContributorTest, InitialStateAndRegistryFollowEngineContext)
{
	using Registry = spk::Registry<Contributor, spk::Simulation *>;
	static_assert(!std::is_base_of_v<spk::EngineView::Contributor, Contributor>);
	spk::Simulation engine;
	spk::Entity3D entity("caster");
	auto &contributor = entity.addComponent<Contributor>();
	EXPECT_EQ(contributor.owner(), &entity);
	EXPECT_EQ(contributor.shadowMode(), Mode::None);
	EXPECT_TRUE(contributor.meshFilter().instances().empty());
	EXPECT_EQ(contributor.meshFilter().baseTransform(), spk::Matrix4x4::identity());
	EXPECT_TRUE(contributor.layers().empty());
	EXPECT_TRUE(Registry::instance().elements(nullptr).contains(&contributor));

	engine.addEntity(&entity);
	EXPECT_TRUE(Registry::instance().elements(&engine).contains(&contributor));
	EXPECT_FALSE(Registry::instance().elements(nullptr).contains(&contributor));
	engine.removeEntity(&entity);
	EXPECT_FALSE(Registry::instance().elements(&engine).contains(&contributor));
	EXPECT_TRUE(Registry::instance().elements(nullptr).contains(&contributor));
}

TEST(ShadowMapContributorTest, NotificationsAllowObserversToDeriveInvalidationWithoutPublicCachePolicy)
{
	Contributor contributor;
	std::vector<Mode> observedModes;
	Mode lastMode = contributor.shadowMode();
	int staticInvalidations = 0;
	int finalInvalidations = 0;
	auto contract = contributor.subscribeToEdition([&](const Contributor &source) {
		EXPECT_EQ(&source, &contributor);
		const Mode currentMode = source.shadowMode();
		const bool modeChanged = currentMode != lastMode;
		if (modeChanged || currentMode == Mode::Static)
		{
			++staticInvalidations;
		}
		if (modeChanged || currentMode != Mode::None)
		{
			++finalInvalidations;
		}
		lastMode = currentMode;
		observedModes.push_back(currentMode);
	});

	contributor.setShadowMode(Mode::None);
	EXPECT_TRUE(observedModes.empty());
	contributor.bind(makeShadowMesh());
	ASSERT_EQ(observedModes.size(), 1u);
	EXPECT_EQ(observedModes.back(), Mode::None);
	EXPECT_EQ(staticInvalidations, 0);
	EXPECT_EQ(finalInvalidations, 0);

	contributor.setShadowMode(Mode::Dynamic);
	ASSERT_EQ(observedModes.size(), 2u);
	EXPECT_EQ(observedModes.back(), Mode::Dynamic);
	EXPECT_EQ(staticInvalidations, 1);
	EXPECT_EQ(finalInvalidations, 1);
	contributor.setShadowMode(Mode::Dynamic);
	EXPECT_EQ(observedModes.size(), 2u);

	contributor.meshFilter().bind(makeShadowMesh());
	ASSERT_EQ(observedModes.size(), 3u);
	EXPECT_EQ(staticInvalidations, 1);
	EXPECT_EQ(finalInvalidations, 2);

	contributor.setShadowMode(Mode::Static);
	ASSERT_EQ(observedModes.size(), 4u);
	EXPECT_EQ(observedModes.back(), Mode::Static);
	EXPECT_EQ(staticInvalidations, 2);
	EXPECT_EQ(finalInvalidations, 3);
	contributor.bind(makeShadowMesh());
	ASSERT_EQ(observedModes.size(), 5u);
	EXPECT_EQ(staticInvalidations, 3);
	EXPECT_EQ(finalInvalidations, 4);

	contributor.setShadowMode(Mode::None);
	ASSERT_EQ(observedModes.size(), 6u);
	EXPECT_EQ(observedModes.back(), Mode::None);
	EXPECT_EQ(staticInvalidations, 4);
	EXPECT_EQ(finalInvalidations, 5);
	EXPECT_TRUE(contract.isValid());
}

TEST(ShadowMapContributorTest, ParentAndChildShadowModesNeverInherit)
{
	spk::Entity3D parent("parent");
	spk::Entity3D child("child", &parent);
	auto &p = parent.addComponent<Contributor>();
	auto &c = child.addComponent<Contributor>();
	c.setShadowMode(Mode::Dynamic);
	EXPECT_EQ(p.shadowMode(), Mode::None);
	EXPECT_EQ(c.shadowMode(), Mode::Dynamic);
	p.setShadowMode(Mode::Static);
	EXPECT_EQ(c.shadowMode(), Mode::Dynamic);
	c.setShadowMode(Mode::None);
	EXPECT_EQ(p.shadowMode(), Mode::Static);
	p.setShadowMode(Mode::None);
	EXPECT_EQ(c.shadowMode(), Mode::None);
}

TEST(ShadowMapContributorTest, VisualAndShadowComponentsUseTheSameEntityLayers)
{
	spk::Entity3D entity("caster");
	auto &visual = entity.addComponent<spk::RenderingComponent3D>();
	auto &shadow = entity.addComponent<Contributor>();
	entity.addLayer("shared-render-layer");
	EXPECT_EQ(visual.layers(), entity.layers());
	EXPECT_EQ(shadow.layers(), entity.layers());
	EXPECT_EQ(visual.effectiveLayerMask(), entity.layerMask());
	EXPECT_EQ(shadow.effectiveLayerMask(), entity.layerMask());

	spk::EngineView::CaptureContext view;
	view.layers = spk::EngineView::Layers{"shared-render-layer"};
	EXPECT_TRUE(view.isLayerMaskCompatible(visual.effectiveLayerMask()));
	EXPECT_TRUE(view.isLayerMaskCompatible(shadow.effectiveLayerMask()));
	entity.removeLayer("shared-render-layer");
	EXPECT_FALSE(view.isLayerMaskCompatible(visual.effectiveLayerMask()));
	EXPECT_FALSE(view.isLayerMaskCompatible(shadow.effectiveLayerMask()));
}

TEST(ShadowMapContributorTest, TransformNotificationsRemainObservableForFutureShadowSystem)
{
	spk::Entity3D parent("parent");
	spk::Entity3D child("child", &parent);
	auto &shadow = child.addComponent<Contributor>();
	shadow.setShadowMode(Mode::Dynamic);
	int edits = 0;
	auto contract = parent.transform().subscribeToEdition([&](const spk::Transform3D &) {
		++edits;
	});
	parent.transform().place({2.0f, 0.0f, 0.0f});
	EXPECT_EQ(edits, 1);
	const auto world = child.transform().modelMatrix() * spk::Vector4{0.0f, 0.0f, 0.0f, 1.0f};
	EXPECT_FLOAT_EQ(world.x, 2.0f);
	EXPECT_EQ(shadow.shadowMode(), Mode::Dynamic);
	EXPECT_TRUE(contract.isValid());
}

TEST(ShadowMapContributorTest, ReattachmentChangesEffectiveLayersAndDetachClearsThem)
{
	spk::Entity3D first("first");
	spk::Entity3D second("second");
	first.addLayer("first-render-layer");
	second.addLayer("second-render-layer");
	spk::RenderingComponent3D visual("visual");
	Contributor shadow;
	visual.attach(&first);
	shadow.attach(&first);
	EXPECT_EQ(visual.effectiveLayerMask(), first.layerMask());
	EXPECT_EQ(shadow.effectiveLayerMask(), first.layerMask());
	visual.attach(&second);
	shadow.attach(&second);
	EXPECT_EQ(visual.effectiveLayerMask(), second.layerMask());
	EXPECT_EQ(shadow.effectiveLayerMask(), second.layerMask());
	visual.attach(nullptr);
	shadow.attach(nullptr);
	EXPECT_TRUE(visual.layers().empty());
	EXPECT_TRUE(shadow.layers().empty());
	EXPECT_TRUE(visual.effectiveLayerMask().none());
	EXPECT_TRUE(shadow.effectiveLayerMask().none());
}
