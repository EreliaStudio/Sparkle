#pragma once

#include <array>
#include <numbers>

#include "core/math/constants.hpp"
#include "core/math/vector3.hpp"

namespace spk
{
	class Quaternion
	{
	private:
		static constexpr float radians(float degrees) noexcept
		{
			return degrees * Constants::Pi / Constants::DegreesPerHalfTurn;
		}

		static constexpr float degrees(float radians) noexcept
		{
			return radians * Constants::DegreesPerHalfTurn / Constants::Pi;
		}

	public:
		union {
			struct
			{
				float x;
				float y;
				float z;
				float w;
			};
			std::array<float, 4> data;
		};

		constexpr Quaternion() noexcept :
			x(0.0f),
			y(0.0f),
			z(0.0f),
			w(1.0f)
		{
		}

		constexpr Quaternion(float x, float y, float z, float w) noexcept :
			x(x),
			y(y),
			z(z),
			w(w)
		{
		}

		[[nodiscard]] constexpr bool operator==(const Quaternion &other) const noexcept
		{
			return other.x == x && other.y == y && other.z == z && other.w == w;
		}

		[[nodiscard]] constexpr bool operator!=(const Quaternion &other) const noexcept
		{
			return !this->operator==(other);
		}

		[[nodiscard]] static constexpr Quaternion identity() noexcept
		{
			return {};
		}

		[[nodiscard]] constexpr Quaternion operator*(const Quaternion &other) const noexcept
		{
			return {
				w * other.x + x * other.w + y * other.z - z * other.y,
				w * other.y - x * other.z + y * other.w + z * other.x,
				w * other.z + x * other.y - y * other.x + z * other.w,
				w * other.w - x * other.x - y * other.y - z * other.z};
		}

		[[nodiscard]] constexpr Quaternion conjugated() const noexcept
		{
			return {-x, -y, -z, w};
		}

		[[nodiscard]] Quaternion inversed() const;

		[[nodiscard]] static Quaternion fromAxisAngle(const Vector3 &axis, float angle);
		[[nodiscard]] static Quaternion fromEuler(const Vector3 &angles);

		[[nodiscard]] Quaternion normalized() const;
		[[nodiscard]] constexpr float dot(const Quaternion &q) const noexcept
		{
			return x * q.x + y * q.y + z * q.z + w * q.w;
		}

		// Returns one canonical Euler representation. At gimbal lock, yaw is
		// zero and roll contains the coupled roll/yaw rotation.
		[[nodiscard]] Vector3 toEuler() const;

		[[nodiscard]] static Quaternion slerp(const Quaternion &from, const Quaternion &to, float alpha);
		[[nodiscard]] static Quaternion lookAt(const Vector3 &from, const Vector3 &to, const Vector3 &up = {0, 1, 0});
	};
}
