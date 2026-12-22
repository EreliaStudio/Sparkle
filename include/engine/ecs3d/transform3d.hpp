#pragma once

#include "core/container/cached_data.hpp"
#include "core/base/contract_provider.hpp"
#include "core/math/matrix.hpp"
#include "core/math/quaternion.hpp"
#include "core/math/vector3.hpp"
#include "engine/ecs3d/component3d.hpp"
#include "engine/ecs/reference_frame.hpp"
#include "engine/ecs/registry.hpp"

#include <string>

namespace spk
{
	class Entity;
	class Entity3D;

	class Transform3D : public Component3D,
						public Registry<Transform3D, Simulation *>::Object
	{
		friend class Entity3D;

	public:
		using OnEditionContractProvider = ContractProvider<const Transform3D &>;
		using OnEditionCallback = OnEditionContractProvider::callback_type;
		using OnEditionContract = OnEditionContractProvider::Contract;

	private:
		Vector3 _position = {0.0f, 0.0f, 0.0f};
		Vector3 _scale = {1.0f, 1.0f, 1.0f};
		Quaternion _rotation = Quaternion::identity();

		OnEditionContractProvider _onEditionContractProvider;

		[[nodiscard]] const Transform3D *_parentTransform() const;

		CachedData<Vector3> _worldPosition;
		CachedData<Vector3> _worldScale;
		CachedData<Quaternion> _worldRotation;
		CachedData<Matrix4x4> _localModelMatrix;
		CachedData<Matrix4x4> _inverseLocalModelMatrix;
		CachedData<Matrix4x4> _modelMatrix;
		CachedData<Matrix4x4> _inverseModelMatrix;

		void _clearWorldCaches();
		void _clearAllCaches();

		static void _clearWorldCachesRecursively(Entity &entity);
		void _clearDescendantWorldCaches();
		void _notifyDescendantEditions();
		void _notifyEdition();

	public:
		explicit Transform3D(const std::string &name);

		[[nodiscard]] OnEditionContract subscribeToEdition(OnEditionCallback callback);

		[[nodiscard]] const Vector3 &position(ReferenceFrame referenceFrame = ReferenceFrame::Local) const;
		[[nodiscard]] const Vector3 &scale(ReferenceFrame referenceFrame = ReferenceFrame::Local) const;
		[[nodiscard]] const Quaternion &rotation(ReferenceFrame referenceFrame = ReferenceFrame::Local) const;
		[[nodiscard]] Vector3 eulerRotation(ReferenceFrame referenceFrame = ReferenceFrame::Local) const;

		void setPose(const Vector3 &position, const Quaternion &rotation);
		void place(const Vector3 &position);
		void move(const Vector3 &delta);
		void rescale(const Vector3 &scale);
		void setRotation(const Quaternion &rotation);
		void setEulerRotation(const Vector3 &rotation);
		void rotate(const Quaternion &rotation);
		void rotate(const Vector3 &rotation);
		void rotate(const Vector3 &axis, float angle);

		[[nodiscard]] const Matrix4x4 &localModelMatrix() const;
		[[nodiscard]] const Matrix4x4 &inverseLocalModelMatrix() const;
		[[nodiscard]] const Matrix4x4 &modelMatrix() const;
		[[nodiscard]] const Matrix4x4 &inverseModelMatrix() const;
	};
}
