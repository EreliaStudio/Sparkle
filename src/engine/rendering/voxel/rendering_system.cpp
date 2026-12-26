#include "engine/rendering/voxel/rendering_system.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/base/exception.hpp"
#include "engine/lighting/system.hpp"
#include "engine/rendering/command/camera_uniform_render_command.hpp"
#include "engine/rendering/voxel/draw_voxel_command.hpp"
#include "engine/rendering/voxel/model_3d.hpp"
#include "engine/rendering/voxel/renderer.hpp"
#include "engine/ecs/reference_frame.hpp"
#include "engine/ecs3d/transform3d.hpp"

namespace spk::Voxel
{
	namespace
	{
		struct BucketKey
		{
			const std::vector<Definition::Slot> *slots;
			const spk::Palette::Materials *materials;

			[[nodiscard]] bool operator==(const BucketKey &) const = default;
		};

		struct BucketHash
		{
			[[nodiscard]] std::size_t operator()(const BucketKey &key) const noexcept
			{
				const auto geometry = std::hash<const void *>{}(key.slots);
				const auto palette = std::hash<const void *>{}(key.materials);
				return geometry ^ (palette + 0x9e3779b9 + (geometry << 6) + (geometry >> 2));
			}
		};

		struct Bucket
		{
			Geometry geometry;
			std::optional<MeshBuffer> opaqueLayout;
			std::optional<MeshBuffer> translucentLayout;
			spk::Palette palette;
			std::vector<std::uint32_t> materialRemap;
			std::vector<spk::Matrix4x4> models;
		};

		void validateScale(const spk::Vector3 &scale)
		{
			const auto valid = [](float a, float b) {
				return std::abs(a - b) <= 1.0e-5f * std::max(1.0f, std::abs(a));
			};
			if (!std::isfinite(scale.x) || !std::isfinite(scale.y) || !std::isfinite(scale.z) ||
				scale.x <= 0.0f || !valid(scale.x, scale.y) || !valid(scale.x, scale.z))
			{
				throw spk::Exception("Voxel RenderingSystem: only positive uniform scales are supported");
			}
		}

		void validateModelMatrix(const Matrix4x4 &matrix)
		{
			// The voxel shader assumes a positive uniform scale and an
			// orthogonal world basis, including the complete joint chain.
			const Vector3 x{matrix[0][0], matrix[0][1], matrix[0][2]};
			const Vector3 y{matrix[1][0], matrix[1][1], matrix[1][2]};
			const Vector3 z{matrix[2][0], matrix[2][1], matrix[2][2]};
			const float sx = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
			const float sy = std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z);
			const float sz = std::sqrt(z.x * z.x + z.y * z.y + z.z * z.z);
			validateScale({sx, sy, sz});
			const auto dot = [](const Vector3 &a, const Vector3 &b) {
				return a.x * b.x + a.y * b.y + a.z * b.z;
			};
			const float tolerance = 1.0e-5f * sx * sx;
			const float determinant = x.x * (y.y * z.z - y.z * z.y) - x.y * (y.x * z.z - y.z * z.x) + x.z * (y.x * z.y - y.y * z.x);
			if (std::abs(dot(x, y)) > tolerance || std::abs(dot(x, z)) > tolerance || std::abs(dot(y, z)) > tolerance || !(determinant > 0.0f))
			{
				throw spk::Exception("Voxel RenderingSystem: model parts require a positive uniform scale without shear");
			}
		}

		void appendBucket(
			std::vector<Bucket> &buckets,
			std::unordered_map<BucketKey, std::size_t, BucketHash> &indices,
			const Graphics &renderer,
			const spk::Matrix4x4 &model)
		{
			if (renderer.geometry() == nullptr || renderer.palette() == nullptr ||
				(renderer.geometry()->opaqueMesh().empty() && renderer.geometry()->transparentMesh().empty()))
			{
				return;
			}
			const BucketKey key{&renderer.geometry()->materialSlots(), &renderer.palette()->materials()};
			const auto [position, inserted] = indices.try_emplace(key, buckets.size());
			if (inserted)
			{
				const auto opaque = renderer.opaqueLayout() == nullptr ? std::optional<MeshBuffer>{} : std::optional<MeshBuffer>{*renderer.opaqueLayout()};
				const auto translucent = renderer.translucentLayout() == nullptr ? std::optional<MeshBuffer>{} : std::optional<MeshBuffer>{*renderer.translucentLayout()};
				buckets.push_back({*renderer.geometry(), opaque, translucent, *renderer.palette(), renderer.materialRemap(), {model}});
			}
			else
			{
				buckets[position->second].models.push_back(model);
			}
		}
	}

	RenderingSystem::RenderingSystem() :
		spk::RenderingSystem("Voxel rendering")
	{
	}

	void RenderingSystem::buildViewRenderSnapshot(
		spk::RenderSnapshot::Builder &builder,
		const spk::EngineView::CaptureContext &context)
	{
		std::vector<Bucket> buckets;
		std::unordered_map<BucketKey, std::size_t, BucketHash> indices;
		for (const Renderer *renderer : spk::Registry<Renderer, spk::Simulation *>::instance().elements(engine()))
		{
			if (!renderer->canContribute() || !context.isLayerMaskCompatible(renderer->effectiveLayerMask()) ||
				renderer->owner() == nullptr || renderer->geometry() == nullptr || renderer->palette() == nullptr)
			{
				continue;
			}
			if (renderer->geometry()->opaqueMesh().empty() &&
				renderer->geometry()->transparentMesh().empty())
			{
				continue;
			}
			const auto &transform = renderer->owner()->transform();
			validateScale(transform.scale(spk::ReferenceFrame::World));
			appendBucket(buckets, indices, *renderer, transform.modelMatrix());
		}
		for (const Model3DRenderer *renderer : spk::Registry<Model3DRenderer, spk::Simulation *>::instance().elements(engine()))
		{
			if (!renderer->canContribute() || !context.isLayerMaskCompatible(renderer->effectiveLayerMask()) ||
				renderer->owner() == nullptr || renderer->model() == nullptr)
			{
				continue;
			}
			const auto world = renderer->owner()->transform().modelMatrix();
			renderer->model()->visitGraphics(world, [&](const Model3DGraphics &graphics, const Matrix4x4 &matrix) {
				if (graphics.opaqueLayout() != nullptr || graphics.translucentLayout() != nullptr)
				{
					validateModelMatrix(matrix);
					appendBucket(buckets, indices, graphics, matrix);
				}
			});
		}
		const Light::Selection emptySelection;
		const auto &selection = context.lightSelection ? *context.lightSelection : emptySelection;
		const auto lighting = std::make_shared<const Lighting::System>(selection, context.ambientRGB, context.lightChannel, context.captureOrdinal, context.shadowResultCollection);
		const auto camera = std::make_shared<const CameraUniformRenderCommand>(context.cameraSnapshot);
		for (auto &bucket : buckets)
		{
			if (!bucket.geometry.opaqueMesh().empty())
			{
				builder.renderPass(spk::EngineView::OpaquePassKey).emplace<spk::DrawVoxelCommand>(bucket.geometry, bucket.palette, bucket.materialRemap, bucket.models, lighting, camera, spk::DrawVoxelCommand::Mode::Opaque, *bucket.opaqueLayout);
			}
			if (!bucket.geometry.transparentMesh().empty())
			{
				builder.renderPass(spk::EngineView::WBOITPassKey).emplace<spk::DrawVoxelCommand>(std::move(bucket.geometry), bucket.palette, std::move(bucket.materialRemap), std::move(bucket.models), lighting, camera, spk::DrawVoxelCommand::Mode::Translucent, *bucket.translucentLayout);
			}
		}
	}
}
