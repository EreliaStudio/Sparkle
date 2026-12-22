#include "engine/rendering/camera_component3d.hpp"

#include <stdexcept>
#include <utility>

#include "core/base/exception.hpp"
#include "engine/rendering/engine_view.hpp"
#include "engine/ecs3d/transform3d.hpp"

namespace spk
{
	CameraComponent3D::OnProjectionEditionContract CameraComponent3D::subscribeToProjectionEdition(ContractProvider<>::callback_type callback)
	{
		return _onProjectionEdition.subscribe(std::move(callback));
	}

	void CameraComponent3D::_refreshViewCache() const
	{
		if (owner() == nullptr)
		{
			throw std::logic_error("CameraComponent3D requires an Entity3D owner");
		}

		const Transform3D &transform = owner()->transform();
		const WorldPose pose{transform.position(ReferenceFrame::World), transform.rotation(ReferenceFrame::World)};
		if (_cachedWorldPose == pose)
		{
			return;
		}

		_cachedWorldPose = pose;
		_view.invalidate();
		_inverseView.invalidate();
	}

	void CameraComponent3D::setProjectionMode(Camera3D::ProjectionMode mode)
	{
		if (_projection.projectionMode() != mode)
		{
			_projection.setProjectionMode(mode);
			_onProjectionEdition.trigger();
		}
	}

	void CameraComponent3D::setPerspective(float fieldOfView, float aspectRatio, float nearPlane, float farPlane)
	{
		const Matrix4x4 before = _projection.projectionMatrix();
		const auto mode = _projection.projectionMode();
		_projection.setPerspective(fieldOfView, aspectRatio, nearPlane, farPlane);
		if (mode != _projection.projectionMode() || before != _projection.projectionMatrix())
		{
			_onProjectionEdition.trigger();
		}
	}

	void CameraComponent3D::setOrthographic(float left, float right, float bottom, float top, float nearPlane, float farPlane)
	{
		const Matrix4x4 before = _projection.projectionMatrix();
		const auto mode = _projection.projectionMode();
		_projection.setOrthographic(left, right, bottom, top, nearPlane, farPlane);
		if (mode != _projection.projectionMode() || before != _projection.projectionMatrix())
		{
			_onProjectionEdition.trigger();
		}
	}

	Camera3D::ProjectionMode CameraComponent3D::projectionMode() const noexcept
	{
		return _projection.projectionMode();
	}

	const Matrix4x4 &CameraComponent3D::projectionMatrix() const noexcept
	{
		return _projection.projectionMatrix();
	}

	Camera3D CameraComponent3D::captureCamera() const
	{
		_refreshViewCache();
		Camera3D result = _projection;
		result.setPosition(_cachedWorldPose->position);
		result.setRotation(_cachedWorldPose->rotation);
		return result;
	}

	const Matrix4x4 &CameraComponent3D::viewMatrix() const
	{
		_refreshViewCache();
		return _view.get();
	}

	const Matrix4x4 &CameraComponent3D::inverseViewMatrix() const
	{
		_refreshViewCache();
		return _inverseView.get();
	}

	Matrix4x4 CameraComponent3D::viewProjectionMatrix() const
	{
		return projectionMatrix() * viewMatrix();
	}
	EngineView &CameraComponent3D::view(const std::string &name)
	{
		auto *engine = dynamic_cast<EngineViewProvider *>(context());
		if (engine == nullptr)
		{
			throw spk::Exception("CameraComponent3D is not attached to a graphical Engine");
		}
		EngineView &candidate = engine->view(name);
		if (candidate.camera() != this)
		{
			throw spk::Exception("EngineView [" + name + "] is not attached to this camera");
		}
		return candidate;
	}

	const EngineView &CameraComponent3D::view(const std::string &name) const
	{
		auto *engine = dynamic_cast<const EngineViewProvider *>(context());
		if (engine == nullptr)
		{
			throw spk::Exception("CameraComponent3D is not attached to a graphical Engine");
		}
		const EngineView &candidate = engine->view(name);
		if (candidate.camera() != this)
		{
			throw spk::Exception("EngineView [" + name + "] is not attached to this camera");
		}
		return candidate;
	}

}
