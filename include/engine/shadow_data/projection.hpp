#pragma once

#include <array>
#include <span>

#include "engine/shadow_data/constants.hpp"
#include "core/geometry/axis_aligned_box.hpp"
#include "core/geometry/camera_3d.hpp"
#include "core/math/matrix.hpp"
#include "engine/light/selection.hpp"

namespace spk::ShadowMap
{
	struct Projection
	{
		Matrix4x4 viewProjection = Matrix4x4::identity();
		float nearPlane = 0.0f;
		float farPlane = 0.0f;
		float splitFar = 0.0f;
		float worldPerTexel = 0.0f;
		float splitNear = 0.0f;
		spk::Geometry::AxisAlignedBox lightSpaceCoverage{};
		static constexpr std::size_t CascadeCount = ::spk::ShadowMap::Constants::DirectionalCascadeCount;

		[[nodiscard]] static std::array<Projection, 6> point(const Light::Selection::Entry &light);
		[[nodiscard]] static Projection spot(const Light::Selection::Entry &light);
		[[nodiscard]] static Projection directional(const Light::Selection::Entry &light, const Camera3D &camera);
		[[nodiscard]] static std::array<Projection, CascadeCount> directionalCascades(
			const Light::Selection::Entry &light, const Camera3D &camera, std::span<const spk::Geometry::AxisAlignedBox> casters, std::size_t count = CascadeCount, std::span<const Projection> previousProjections = {});
		[[nodiscard]] bool intersects(const spk::Geometry::AxisAlignedBox &bounds) const;
	};
}
