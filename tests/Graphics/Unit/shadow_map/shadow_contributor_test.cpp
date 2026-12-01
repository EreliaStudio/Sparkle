#include <gtest/gtest.h>

#include <type_traits>
#include <utility>
#include <vector>

#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/registry.hpp"
#include "engine/transform3d.hpp"
#include "geometry/shadow_mesh.hpp"
#include "geometry/texture_mesh_3d.hpp"
#include "math/vector4.hpp"
#include "rendering/engine/engine_view.hpp"
#include "rendering/engine/rendering_component.hpp"
#include "shadow_map/contributor.hpp"
#include "shadow_map/mesh_filter.hpp"

namespace
{
	using spk::ShadowMap::Contributor;
	using spk::ShadowMap::Mesh;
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
	using Registry = spk::Registry<Contributor, spk::EngineHeadless *>;
	static_assert(!std::is_base_of_v<spk::EngineView::Contributor, Contributor>);
	spk::EngineHeadless engine;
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

TEST(ShadowMapContributorTest, LayersAreSeparateFromVisualComponentsAndNotifyOnChange)
{
	spk::Entity3D entity("caster");
	auto &visual = entity.addComponent<spk::RenderingComponent3D>();
	auto &shadow = entity.addComponent<Contributor>();
	visual.setLayers({"visual"});
	int count = 0;
	auto contract = shadow.subscribeToEdition([&](const Contributor &source) {
		EXPECT_EQ(&source, &shadow);
		++count;
	});
	shadow.setLayers({"shadow"});
	shadow.setLayers({"shadow"});
	EXPECT_EQ(count, 1);
	EXPECT_EQ(shadow.layers(), (Contributor::Layers{"shadow"}));
	EXPECT_EQ(visual.layers(), (spk::EngineView::Layers{"visual"}));

	spk::EngineView::CaptureContext view;
	EXPECT_TRUE(view.isLayerCompatible(shadow.layers()));
	view.layers = spk::EngineView::Layers{"visual"};
	EXPECT_FALSE(view.isLayerCompatible(shadow.layers()));
	view.layers = spk::EngineView::Layers{"shadow"};
	EXPECT_TRUE(view.isLayerCompatible(shadow.layers()));
	shadow.setLayers({});
	EXPECT_EQ(count, 2);
	EXPECT_FALSE(view.isLayerCompatible(shadow.layers()));
	EXPECT_TRUE(contract.isValid());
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

TEST(ShadowMapContributorTest, EntityLayersAreInheritedUnlessExplicitlyOverridden)
{
	spk::Entity3D entity("caster");
	auto &visual = entity.addComponent<spk::RenderingComponent3D>();
	auto &shadow = entity.addComponent<Contributor>();
	spk::EngineView::CaptureContext view;
	entity.setLayers({"inherited-render-test"});
	view.layers = spk::EngineView::Layers{"inherited-render-test"};
	EXPECT_TRUE(view.isLayerMaskCompatible(visual.effectiveLayerMask()));
	EXPECT_TRUE(view.isLayerMaskCompatible(shadow.effectiveLayerMask()));
	entity.setLayers({"changed-render-test"});
	EXPECT_FALSE(view.isLayerMaskCompatible(visual.effectiveLayerMask()));
	EXPECT_FALSE(view.isLayerMaskCompatible(shadow.effectiveLayerMask()));
	visual.setLayers({"inherited-render-test"});
	shadow.setLayers({"inherited-render-test"});
	EXPECT_TRUE(view.isLayerMaskCompatible(visual.effectiveLayerMask()));
	EXPECT_TRUE(view.isLayerMaskCompatible(shadow.effectiveLayerMask()));
	visual.clearLayerOverride();
	shadow.clearLayerOverride();
	EXPECT_FALSE(view.isLayerMaskCompatible(visual.effectiveLayerMask()));
	EXPECT_FALSE(view.isLayerMaskCompatible(shadow.effectiveLayerMask()));
	view.layers = spk::EngineView::Layers{};
	EXPECT_FALSE(view.isLayerMaskCompatible(visual.effectiveLayerMask()));
	view.layers.reset();
	EXPECT_TRUE(view.isLayerMaskCompatible(visual.effectiveLayerMask()));
}
