#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <variant>

#include "design_pattern/contract_provider.hpp"
#include "engine/behaviour3d.hpp"
#include "engine/transform3d.hpp"
#include "engine/registry.hpp"
#include "exception.hpp"
#include "geometry/intersection.hpp"
#include "geometry/triangle_mesh.hpp"
#include "math/quaternion.hpp"

namespace spk
{
	class CollisionSystem;

	class Collider : public Behaviour3D,
					 public Registry<Collider, EngineHeadless *>::Object
	{
	public:
		enum class Mode
		{
			Solid,
			Trigger,
			QueryOnly
		};

		using OnEditionContractProvider = ContractProvider<const Collider &>;
		using OnEditionContract = OnEditionContractProvider::Contract;
		using OnEditionCallback = OnEditionContractProvider::callback_type;

	protected:
		using Shape = std::variant<Geometry::Sphere, Geometry::AxisAlignedBox, Geometry::Capsule, TriangleMesh>;

	private:
		friend class CollisionSystem;
		inline static std::atomic_uint64_t _nextConstructionOrder{1};
		const std::uint64_t _constructionOrder = _nextConstructionOrder.fetch_add(1, std::memory_order_relaxed);
		Vector3 _center{};
		Quaternion _orientation{};
		std::uint32_t _category = 1;
		std::uint32_t _mask = std::numeric_limits<std::uint32_t>::max();
		Mode _mode = Mode::Solid;
		std::uint64_t _revision = 0;
		OnEditionContractProvider _onEdition;
		Transform3D::OnEditionContract _transformEditionContract;

	protected:
		explicit Collider(const std::string &name) :
			Behaviour3D(name)
		{
		}

		[[nodiscard]] virtual Shape _captureShape() const = 0;

		void _notifyEdition()
		{
			++_revision;
			_onEdition.trigger(*this);
		}

		static void _requirePositive(double value)
		{
			if (!std::isfinite(value) || value <= 0.0)
			{
				throw Exception("Collider dimensions must be finite and positive");
			}
		}

	public:
		~Collider() override = default;

		void attach(Entity *entity) override
		{
			if (entity == owner())
			{
				return;
			}
			// Validate the new owner before releasing the previous subscription.
			Behaviour3D::attach(entity);
			_transformEditionContract.resign();
			if (auto *attached = owner(); attached != nullptr)
			{
				_transformEditionContract = attached->transform().subscribeToEdition([this](const Transform3D &) {
					_notifyEdition();
				});
			}
			_notifyEdition();
		}

		[[nodiscard]] const Vector3 &center() const noexcept
		{
			return _center;
		}

		void setCenter(const Vector3 &center)
		{
			if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z))
			{
				throw Exception("Collider center must be finite");
			}
			_center = center;
			_notifyEdition();
		}

		[[nodiscard]] const Quaternion &orientation() const noexcept
		{
			return _orientation;
		}

		void setOrientation(const Quaternion &orientation)
		{
			const double length = std::hypot(std::hypot(static_cast<double>(orientation.x), static_cast<double>(orientation.y)), std::hypot(static_cast<double>(orientation.z), static_cast<double>(orientation.w)));
			if (!std::isfinite(length) || length == 0.0)
			{
				throw Exception("Collider orientation must be finite and nonzero");
			}
			_orientation = {static_cast<float>(orientation.x / length), static_cast<float>(orientation.y / length), static_cast<float>(orientation.z / length), static_cast<float>(orientation.w / length)};
			_notifyEdition();
		}

		[[nodiscard]] std::uint32_t category() const noexcept
		{
			return _category;
		}

		void setCategory(std::uint32_t category)
		{
			_category = category;
			_notifyEdition();
		}

		[[nodiscard]] std::uint32_t mask() const noexcept
		{
			return _mask;
		}

		void setMask(std::uint32_t mask)
		{
			_mask = mask;
			_notifyEdition();
		}

		[[nodiscard]] Mode mode() const noexcept
		{
			return _mode;
		}

		void setMode(Mode mode)
		{
			if (mode != Mode::Solid && mode != Mode::Trigger && mode != Mode::QueryOnly)
			{
				throw Exception("Invalid collider mode");
			}
			_mode = mode;
			_notifyEdition();
		}

		[[nodiscard]] std::uint64_t revision() const noexcept
		{
			return _revision;
		}

		[[nodiscard]] OnEditionContract subscribeToEdition(OnEditionCallback callback)
		{
			return _onEdition.subscribe(std::move(callback));
		}
	};
}
