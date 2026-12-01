#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "collision/sphere_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/transform3d.hpp"
#include "engine_view_test_utils.hpp"
#include "exception.hpp"

namespace
{
	using Fixture = sparkle_test::engine_view::Fixture;
	using Context = spk::EngineView::CaptureContext;

	void execute(const std::shared_ptr<const spk::RenderSnapshot> &snapshot)
	{
		spk::Window::Surface surface{"engine-view-snapshot-test"};
		spk::RenderContext context{surface};
		snapshot->execute(context);
	}
}

TEST(EngineViewSnapshotTest, MultipleViewsShareContributorsButHaveIndependentContexts)
{
	Fixture fixture;
	fixture.addView("a");
	fixture.addView("b");
	auto &probe = fixture.record("shared");
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 2u);
	fixture.executeLatest();
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"a:shared", "b:shared"}));
}

TEST(EngineViewSnapshotTest, LogicalUpdateDoesNotCaptureOrPublish)
{
	Fixture fixture;
	fixture.addView("view");
	auto &probe = fixture.record("value");
	spk::UpdateContext update{};
	fixture.engine.updateState(update);
	EXPECT_EQ(probe.contributions, 0u);
	EXPECT_EQ(fixture.engine.latestRenderSnapshot(), nullptr);
}

TEST(EngineViewSnapshotTest, CapturesAreBuiltOnCPUWithoutGraphicsContext)
{
	Fixture fixture;
	fixture.addView("view");
	fixture.record("value");
	EXPECT_NO_THROW(fixture.engine.refreshRenderSnapshot());
	fixture.executeLatest();
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"view:value"}));
}

TEST(EngineViewSnapshotTest, MutationAfterCaptureDoesNotChangeOldCommands)
{
	Fixture fixture;
	fixture.addView("view");
	auto &probe = fixture.record("old");
	fixture.engine.refreshRenderSnapshot();
	auto historical = fixture.engine.latestRenderSnapshot();
	probe.callback = [&fixture](spk::RenderSnapshot::Builder &builder, const Context &ctx) {
		builder.renderPass(spk::EngineView::OpaquePassKey)
			.emplace<sparkle_test::engine_view::RecordCommand>(fixture.log, ctx.name + ":new");
	};
	fixture.engine.refreshRenderSnapshot();
	execute(historical);
	fixture.executeLatest();
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"view:old", "view:new"}));
}

TEST(EngineViewSnapshotTest, CameraMatricesAreCopiedWhenCapturing)
{
	Fixture fixture;
	fixture.addView("view");
	std::vector<float> capturedValues;
	auto &probe = fixture.engine.root().addBehaviour<sparkle_test::engine_view::Probe>();
	probe.callback = [&](spk::RenderSnapshot::Builder &, const Context &ctx) {
		capturedValues.push_back(ctx.viewMatrix[3][0]);
	};
	fixture.engine.refreshRenderSnapshot();
	const float before = capturedValues.back();
	fixture.cameraEntity.transform().move({4, 0, 0});
	fixture.engine.refreshRenderSnapshot();
	EXPECT_NE(before, capturedValues.back());
	EXPECT_NEAR(capturedValues.back(), -4.0f, 0.0001f);
}

TEST(EngineViewSnapshotTest, ViewParametersAreCapturedBeforeContributorChangesThem)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	view.setResolution({300, 200});
	view.setBackgroundColor({0.2f, 0.3f, 0.4f});
	view.setExposure(2.0f);
	view.setTargetFPS(75.0f);
	auto &probe = fixture.engine.root().addBehaviour<sparkle_test::engine_view::Probe>();
	probe.callback = [&](spk::RenderSnapshot::Builder &, const Context &ctx) {
		EXPECT_EQ(ctx.name, "view");
		EXPECT_EQ(ctx.identity, view.identity());
		EXPECT_EQ(ctx.resolution, spk::Vector2UInt(300, 200));
		EXPECT_EQ(ctx.backgroundColor, (spk::RGB{0.2f, 0.3f, 0.4f}));
		EXPECT_FLOAT_EQ(ctx.exposure, 2.0f);
		EXPECT_FLOAT_EQ(ctx.targetFPS, 75.0f);
		EXPECT_FLOAT_EQ(ctx.viewProjectionMatrix[0][0], ctx.projectionMatrix[0][0]);
		view.setExposure(3.0f);
	};
	fixture.engine.refreshRenderSnapshot();
	EXPECT_FLOAT_EQ(view.exposure(), 3.0f);
}

TEST(EngineViewSnapshotTest, FailedCaptureKeepsPreviouslyPublishedSnapshot)
{
	Fixture fixture;
	fixture.addView("view");
	auto &probe = fixture.record("stable");
	fixture.engine.refreshRenderSnapshot();
	auto stable = fixture.engine.latestRenderSnapshot();
	probe.callback = [](spk::RenderSnapshot::Builder &, const Context &) {
		throw spk::Exception("deliberate failure");
	};
	EXPECT_THROW(fixture.engine.refreshRenderSnapshot(), spk::Exception);
	EXPECT_EQ(fixture.engine.latestRenderSnapshot(), stable);
	execute(stable);
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"view:stable"}));
}

TEST(EngineViewSnapshotTest, DetachedCameraPreventsAnyNewViewContribution)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &probe = fixture.record("previous");
	fixture.engine.refreshRenderSnapshot();
	auto previous = fixture.engine.latestRenderSnapshot();
	view.detachCamera();
	fixture.engine.refreshRenderSnapshot();
	auto detached = fixture.engine.latestRenderSnapshot();
	EXPECT_NE(detached, previous);
	EXPECT_EQ(probe.contributions, 1u);
	execute(detached);
	EXPECT_TRUE(fixture.log.empty());
	execute(previous);
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"view:previous"}));
}

TEST(EngineViewSnapshotTest, RemovingViewKeepsOldSnapshotUsable)
{
	Fixture fixture;
	fixture.addView("removed");
	fixture.record("visible");
	fixture.engine.refreshRenderSnapshot();
	auto previous = fixture.engine.latestRenderSnapshot();
	fixture.engine.removeView("removed");
	fixture.engine.refreshRenderSnapshot();
	fixture.executeLatest();
	EXPECT_TRUE(fixture.log.empty());
	execute(previous);
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"removed:visible"}));
}

TEST(EngineViewSnapshotTest, ViewRemovedDuringCaptureCannotReappearAtCommit)
{
	Fixture fixture;
	fixture.addView("removed");
	fixture.addView("survivor");
	bool removed = false;
	auto &probe = fixture.record("value");
	probe.callback = [&](spk::RenderSnapshot::Builder &builder, const Context &ctx) {
		if (!removed && ctx.name == "removed")
		{
			removed = true;
			fixture.engine.removeView("removed");
		}
		builder.renderPass(spk::EngineView::OpaquePassKey)
			.emplace<sparkle_test::engine_view::RecordCommand>(fixture.log, ctx.name);
	};
	fixture.engine.refreshRenderSnapshot();
	fixture.executeLatest();
	EXPECT_TRUE(removed);
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"survivor"}));
}

TEST(EngineViewSnapshotTest, HomonymousViewRecreationCannotRestoreOldCapture)
{
	Fixture fixture;
	auto &original = fixture.addView("same");
	const auto oldIdentity = original.identity();
	bool recreated = false;
	auto &probe = fixture.engine.root().addBehaviour<sparkle_test::engine_view::Probe>();
	probe.callback = [&](spk::RenderSnapshot::Builder &builder, const Context &ctx) {
		if (!recreated)
		{
			recreated = true;
			fixture.engine.removeView("same");
			fixture.addView("same");
		}
		builder.renderPass(spk::EngineView::OpaquePassKey)
			.emplace<sparkle_test::engine_view::RecordCommand>(fixture.log, std::to_string(ctx.identity));
	};
	fixture.engine.refreshRenderSnapshot();
	EXPECT_NE(fixture.engine.view("same").identity(), oldIdentity);
	fixture.executeLatest();
	EXPECT_EQ(fixture.log, (std::vector<std::string>{std::to_string(fixture.engine.view("same").identity())}));
}

TEST(EngineViewSnapshotTest, TwoConsumersHoldTheSameImmutableSnapshot)
{
	Fixture fixture;
	fixture.addView("view");
	fixture.record("value");
	fixture.engine.refreshRenderSnapshot();
	auto consumerOne = fixture.engine.latestRenderSnapshot();
	auto consumerTwo = fixture.engine.latestRenderSnapshot();
	EXPECT_EQ(consumerOne, consumerTwo);
	execute(consumerOne);
	execute(consumerTwo);
	EXPECT_EQ(fixture.log, (std::vector<std::string>{"view:value", "view:value"}));
}

TEST(EngineViewSnapshotTest, CameraReattachmentResumesSceneContributions)
{
	Fixture fixture;
	auto &view = fixture.addView("view");
	auto &probe = fixture.record("visible");
	view.detachCamera();
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 0u);
	view.setCamera(&fixture.camera);
	fixture.engine.refreshRenderSnapshot();
	EXPECT_EQ(probe.contributions, 1u);
}

TEST(EngineViewSnapshotTest, PickingRetainsCameraAndCollisionCaptureAfterSceneEdits)
{
	Fixture fixture;
	auto &view = fixture.addView("picking");
	view.setPickingEnabled(true);
	(void)fixture.engine.addSystem<spk::CollisionSystem>();
	spk::Entity3D actor("Actor");
	fixture.engine.addEntity(&actor);
	actor.transform().place({0, 0, -4});
	(void)actor.addBehaviour<spk::SphereCollider>();
	std::shared_ptr<const spk::EngineView::PickingFrame> frame;
	auto &probe = fixture.engine.root().addBehaviour<sparkle_test::engine_view::Probe>();
	probe.callback = [&](spk::RenderSnapshot::Builder &, const Context &ctx) {
		frame = ctx.pickingFrame;
	};
	fixture.engine.refreshRenderSnapshot();
	ASSERT_TRUE(frame);
	const auto previous = frame;
	EXPECT_EQ(previous->viewIdentity, view.identity());
	EXPECT_EQ(previous->resolution, view.resolution());
	EXPECT_EQ(previous->collision.size(), 1u);
	const auto originalStamp = previous->collision.stamp();
	actor.transform().place({100, 0, -4});
	fixture.cameraEntity.transform().move({4, 0, 0});
	fixture.engine.refreshRenderSnapshot();
	ASSERT_TRUE(frame);
	EXPECT_NE(frame->captureOrdinal, previous->captureOrdinal);
	EXPECT_NE(frame->collision.stamp(), originalStamp);
	EXPECT_NE(frame->camera.position(), previous->camera.position());
	EXPECT_EQ(previous->collision.stamp(), originalStamp);
	const auto hit = previous->collision.raycast(spk::Geometry::Ray({}, {0, 0, -1}, 10));
	EXPECT_TRUE(hit.hit);
	EXPECT_FALSE(frame->collision.raycast(spk::Geometry::Ray({}, {0, 0, -1}, 10)).hit);

	view.setPickingEnabled(false);
	fixture.engine.refreshRenderSnapshot();
	EXPECT_FALSE(frame);
	fixture.engine.removeEntity(&actor);
}

TEST(EngineViewSnapshotTest, PickingPublicationPairsTextureWithItsHistoricalFrame)
{
	Fixture fixture;
	auto &view = fixture.addView("picking");
	const auto output = view.output();
	spk::Window::Surface surface{"picking-publication-test"};
	const auto texture = spk::Framebuffer::RenderAttachment::create2D({128, 96}, spk::Texture::Format::SRGB8_ALPHA8).texture();
	auto frame = std::make_shared<spk::EngineView::PickingFrame>();
	frame->viewIdentity = view.identity();
	frame->captureOrdinal = 1;
	output->publish(surface, texture, frame);
	const auto published = output->latestFrame(surface);
	EXPECT_TRUE(published.texture.valid());
	EXPECT_EQ(published.picking, frame);
	view.setDetachedOutputPolicy(spk::EngineView::DetachedOutputPolicy::KeepLastFrame);
	view.detachCamera();
	EXPECT_EQ(output->latestFrame(surface).picking, frame);
	view.setDetachedOutputPolicy(spk::EngineView::DetachedOutputPolicy::DefaultTexture);
	EXPECT_FALSE(output->latestFrame(surface).picking);
	view.setCamera(&fixture.camera);
	output->publish(surface, texture);
	EXPECT_FALSE(output->latestFrame(surface).picking);
	EXPECT_EQ(published.picking, frame);
}
