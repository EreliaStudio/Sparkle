#pragma once

#include <array>
#include <span>

#include "engine/light/selection.hpp"
#include "engine/rendering/shadow_map/constants.hpp"
#include "geometry/axis_aligned_box.hpp"
#include "math/camera_3d.hpp"
#include "math/matrix.hpp"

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
