#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "engine_view_test_utils.hpp"
#include "rendering/engine/rendering_system.hpp"
#include <functional>
#include <optional>

namespace
{
	using Fixture = sparkle_test::engine_view::Fixture;
	using Layers = spk::EngineView::Layers;
	using Context = spk::EngineView::CaptureContext;

	class SystemProbe final : public spk::RenderingSystem
	{
	public:
		using ViewCaptureContext = spk::EngineView::CaptureContext;
		std::size_t contributions = 0;
		std::function<void(const ViewCaptureContext &)> callback;

		void buildViewRenderSnapshot(spk::RenderSnapshot::Builder &, const ViewCaptureContext &ctx) override
		{
			++contributions;
			if (callback)
			{
				callback(ctx);
			}
		}
	};
}

TEST(EngineViewLayersTest, UnconfiguredFilterAdmitsUnlayeredContributor)
{
	Fixture fixture;
	fixture.addView("view");
	auto &probe = fixture.record("visible");
	EXPECT_TRUE(probe.layers().empty());
	fixture.engine.refreshRenderSnapshot();
	fixture.executeLatest();
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"view:visible"}));
}

TEST(EngineViewLayersTest, ExplicitEmptyFilterRejectsEverything)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &probe = fixture.record("invisible");
	probe.owner()->setLayers({"A"});
	view.setLayers({});
	fixture.engine.refreshRenderSnapshot();
	fixture.executeLatest();
	EXPECT_EQ(probe.contributions, 0u);
	EXPECT_TRUE(fixture.log.empty());
	EXPECT_TRUE(view.layers().has_value());
	EXPECT_TRUE(view.layers()->empty());
}

TEST(EngineViewLayersTest, MatchingSingleLayerAdmitsContributor)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &probe = fixture.record("visible");
	probe.owner()->setLayers({"foreground"});
	view.setLayers({"foreground"});
	fixture.engine.refreshRenderSnapshot();
	fixture.executeLatest();
	EXPECT_EQ(probe.contributions, 1u);
}

TEST(EngineViewLayersTest, DisjointLayersRejectContributor)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &probe = fixture.record("invisible");
	probe.owner()->setLayers({"foreground"});
	view.setLayers({"background"});
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 0u);
}

TEST(EngineViewLayersTest, MultipleLayersUseNonemptyIntersection)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &probe = fixture.record("visible");
	probe.owner()->setLayers({"sky", "terrain", "characters"});
	view.setLayers({"hud", "characters"});
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 1u);
}

TEST(EngineViewLayersTest, UnlayeredContributorIsExcludedByConfiguredFilter)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &probe = fixture.record("hidden");
	view.setLayers({"foreground"});
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 0u);
}

TEST(EngineViewLayersTest, LayerFilterCanBeReplacedBetweenCaptures)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &probe = fixture.record("visible");
	probe.owner()->setLayers({"A"});
	view.setLayers({"B"});
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 0u);
	view.setLayers({"A"});
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 1u);
}

TEST(EngineViewLayersTest, FilterResetRestoresUnconfiguredAdmission)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &probe = fixture.record("visible");
	view.setLayers({});
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 0u);
	view.clearLayerFilter();
	EXPECT_FALSE(view.layers().has_value());
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 1u);
}

TEST(EngineViewLayersTest, TwoViewsHaveIndependentFilters)
{
	Fixture fixture;
	auto &a = fixture.addView("a");
	auto &b = fixture.addView("b");
	auto &probe = fixture.record("selected");
	probe.owner()->setLayers({"alpha"});
	a.setLayers({"alpha"});
	b.setLayers({"beta"});
	fixture.engine.refreshRenderSnapshot();
	fixture.executeLatest();
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"a:selected"}));
}

TEST(EngineViewLayersTest, CaptureContextHelperSupportsAllThreeFilterModes)
{
	Context context;
	EXPECT_TRUE(context.isLayerCompatible({}));
	EXPECT_TRUE(context.isLayerCompatible({"A"}));
	context.layers = Layers{};
	EXPECT_FALSE(context.isLayerCompatible({}));
	EXPECT_FALSE(context.isLayerCompatible({"A"}));
	context.layers = Layers{"B", "C"};
	EXPECT_FALSE(context.isLayerCompatible({}));
	EXPECT_FALSE(context.isLayerCompatible({"A"}));
	EXPECT_TRUE(context.isLayerCompatible({"A", "C"}));
}

TEST(EngineViewLayersTest, CaptureHelperUsesFrozenFilterNotMutatedView)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	view.setLayers({"A"});
	auto &probe = fixture.engine.root().addBehaviour<sparkle_test::engine_view::Probe>();
	probe.owner()->setLayers({"A"});
	bool captured = false;
	probe.callback = [&](spk::RenderSnapshot::Builder &, const Context &context) {
		captured = true;
		view.setLayers({"B"});
		EXPECT_TRUE(context.isLayerCompatible({"A"}));
		EXPECT_FALSE(context.isLayerCompatible({"B"}));
	};
	fixture.engine.refreshRenderSnapshot();
	EXPECT_TRUE(captured);
	EXPECT_EQ(view.layers(), (std::optional<Layers>{Layers{"B"}}));
}

TEST(EngineViewLayersTest, InactiveContributorDoesNotContribute)
{
	Fixture fixture;
	fixture.addView("view");
	auto &probe = fixture.record("hidden");
	probe.deactivate();
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 0u);
}

TEST(EngineViewLayersTest, RenderingSystemMayFilterInternalLayersExplicitly)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	view.setLayers({"world"});
	auto &probe = fixture.engine.addSystem<SystemProbe>();
	bool selected = false;
	probe.callback = [&](const Context &ctx) {
		selected = ctx.isLayerCompatible({"world"}) && !ctx.isLayerCompatible({"ui"});
	};
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 0u);
	EXPECT_FALSE(selected);
	probe.setLayers({"world"});
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 1u);
	EXPECT_TRUE(selected);
}

TEST(EngineViewLayersTest, EntityCategoryEditsAffectAllAttachedContributors)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &first = fixture.record("first");
	auto &second = fixture.record("second");
	view.setLayers({"shared-view-layer"});
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(first.contributions, 0u);
	EXPECT_EQ(second.contributions, 0u);
	fixture.engine.root().addLayer("shared-view-layer");
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(first.contributions, 1u);
	EXPECT_EQ(second.contributions, 1u);
	fixture.engine.root().removeLayer("shared-view-layer");
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(first.contributions, 1u);
	EXPECT_EQ(second.contributions, 1u);
}

TEST(EngineViewLayersTest, ViewAndSystemFiltersCanBeDeclaredBeforeEntityCategories)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &system = fixture.engine.addSystem<SystemProbe>();
	const Layers names{"late-entity-render-layer"};
	view.setLayers(names);
	system.setLayers(names);
	auto &probe = fixture.record("visible");
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 0u);
	EXPECT_EQ(system.contributions, 1u);
	probe.owner()->setLayers(names);
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 1u);
	EXPECT_EQ(system.contributions, 2u);
}

TEST(EngineViewLayersTest, ManualCaptureContextNameComparisonDoesNotRegisterCategories)
{
	Context context;
	context.layers = Layers{"unregistered-capture-layer"};
	EXPECT_FALSE(spk::NamedMaskRegistry::layers().contains("unregistered-capture-layer"));
	EXPECT_TRUE(context.isLayerCompatible({"unregistered-capture-layer"}));
	EXPECT_FALSE(context.isLayerCompatible({"different-capture-layer"}));
	EXPECT_FALSE(spk::NamedMaskRegistry::layers().contains("unregistered-capture-layer"));
	EXPECT_FALSE(spk::NamedMaskRegistry::layers().contains("different-capture-layer"));
}
