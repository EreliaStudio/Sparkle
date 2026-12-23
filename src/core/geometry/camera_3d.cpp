#include "core/geometry/camera_3d.hpp"

#include <cmath>
#include <stdexcept>

namespace spk
{
	Camera3D::Camera3D(const Camera3D &other) :
		_position(other._position),
		_rotation(other._rotation),
		_projectionMode(other._projectionMode),
		_perspective(other._perspective),
		_orthographic(other._orthographic)
	{
	}

	Camera3D::Camera3D(Camera3D &&other) :
		Camera3D(static_cast<const Camera3D &>(other))
	{
	}

	Camera3D &Camera3D::operator=(const Camera3D &other)
	{
		if (this != &other)
		{
			_position = other._position;
			_rotation = other._rotation;
			_projectionMode = other._projectionMode;
			_perspective = other._perspective;
			_orthographic = other._orthographic;
			_view.invalidate();
			_viewProjection.invalidate();
		}
		return *this;
	}

	Camera3D &Camera3D::operator=(Camera3D &&other)
	{
		return operator=(static_cast<const Camera3D &>(other));
	}

	void Camera3D::setPosition(Vector3 position)
	{
		if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
		{
			throw std::invalid_argument("Camera3D position must be finite");
		}
		if (_position == position)
		{
			return;
		}
		_position = position;
		_view.invalidate();
		_viewProjection.invalidate();
	}

	void Camera3D::setRotation(Quaternion rotation)
	{
		for (const float value : rotation.data)
		{
			if (!std::isfinite(value))
			{
				throw std::invalid_argument("Camera3D rotation must be finite");
			}
		}
		const Quaternion normalized = rotation.normalized();
		if (_rotation == normalized)
		{
			return;
		}
		_rotation = normalized;
		_view.invalidate();
		_viewProjection.invalidate();
	}

	void Camera3D::lookAt(Vector3 target, Vector3 up)
	{
		if (!std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z) ||
			!std::isfinite(up.x) || !std::isfinite(up.y) || !std::isfinite(up.z))
		{
			throw std::invalid_argument("Camera3D lookAt vectors must be finite");
		}
		setRotation(Quaternion::lookAt(_position, target, up));
	}

	void Camera3D::setProjectionMode(ProjectionMode mode)
	{
		if (mode != ProjectionMode::Perspective && mode != ProjectionMode::Orthographic)
		{
			throw std::invalid_argument("Invalid Camera3D projection mode");
		}
		if (_projectionMode == mode)
		{
			return;
		}
		_projectionMode = mode;
		_viewProjection.invalidate();
	}

	void Camera3D::setOrthographic(float left, float right, float bottom, float top, float nearPlane, float farPlane)
	{
		if (!std::isfinite(left) || !std::isfinite(right) || !std::isfinite(bottom) ||
			!std::isfinite(top) || !std::isfinite(nearPlane) || !std::isfinite(farPlane) ||
			right <= left || top <= bottom || farPlane <= nearPlane)
		{
			throw std::invalid_argument("Invalid Camera3D orthographic bounds");
		}
		_orthographic = Matrix4x4::ortho(left, right, bottom, top, nearPlane, farPlane);
		_projectionMode = ProjectionMode::Orthographic;
		_viewProjection.invalidate();
	}

	void Camera3D::setPerspective(float fieldOfView, float aspectRatio, float nearPlane, float farPlane)
	{
		_perspective = Matrix4x4::perspective(fieldOfView, aspectRatio, nearPlane, farPlane);
		_projectionMode = ProjectionMode::Perspective;
		_viewProjection.invalidate();
	}

	const Vector3 &Camera3D::position() const noexcept
	{
		return _position;
	}

	Quaternion Camera3D::rotation() const noexcept
	{
		return _rotation;
	}

	Camera3D::ProjectionMode Camera3D::projectionMode() const noexcept
	{
		return _projectionMode;
	}

	const Matrix4x4 &Camera3D::viewMatrix() const
	{
		return _view.get();
	}

	const Matrix4x4 &Camera3D::projectionMatrix() const noexcept
	{
		return _projectionMode == ProjectionMode::Perspective ? _perspective : _orthographic;
	}

	std::optional<Geometry::Ray> Camera3D::ray(const Vector2Int &pixel, const Rect2D &viewport) const
	{
		const double px = static_cast<double>(pixel.x) - viewport.anchor.x;
		const double py = static_cast<double>(pixel.y) - viewport.anchor.y;
		if (px < 0 || py < 0 || px >= viewport.size.x || py >= viewport.size.y)
		{
			return std::nullopt;
		}
		const double x = 2 * (px + 0.5) / viewport.size.x - 1;
		const double y = 1 - 2 * (py + 0.5) / viewport.size.y;
		const auto &p = projectionMatrix();
		const auto rotationMatrix = Matrix4x4::rotation(_rotation);
		const auto unproject = [&](double depth) {
			const double z = _projectionMode == ProjectionMode::Perspective ? -static_cast<double>(p[3][2]) / (depth + p[2][2]) : (depth - p[3][2]) / p[2][2];
			const double w = _projectionMode == ProjectionMode::Perspective ? -z : 1;
			const double vx = (x * w - p[3][0]) / p[0][0];
			const double vy = (y * w - p[3][1]) / p[1][1];
			TVector3<double> world(_position);
			for (std::size_t i = 0; i < 3; ++i)
			{
				world.data[i] += rotationMatrix[0][i] * vx + rotationMatrix[1][i] * vy + rotationMatrix[2][i] * z;
			}
			return world;
		};
		const auto nearPoint = unproject(-1);
		const auto farPoint = unproject(1);
		const auto delta = farPoint - nearPoint;
		return Geometry::Ray(Vector3(nearPoint), Vector3(delta), delta.length());
	}

	Matrix4x4 Camera3D::viewProjectionMatrix() const
	{
		return _viewProjection.get();
	}
}
