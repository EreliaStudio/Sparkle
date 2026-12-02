#pragma once

#include <optional>
#include <string>

#include "design_pattern/contract_provider.hpp"
#include "engine/component3d.hpp"
#include "engine/transform3d.hpp"
#include "geometry/bvh.hpp"

namespace spk
{
	class Collider : public Component3D,
					 public Geometry::BVH::Leaf
	{
	public:
		using OnEditionContractProvider = ContractProvider<const Collider &>;
		using OnEditionCallback = OnEditionContractProvider::callback_type;
		using OnEditionContract = OnEditionContractProvider::Contract;

	private:
		using Geometry::BVH::Leaf::detachFromBVH;
		using Geometry::BVH::Leaf::refreshBoundingBox;
		using Geometry::BVH::Leaf::refreshCategoryMasks;

		mutable std::optional<Geometry::AxisAlignedBox> _boundingBox;
		OnEditionContractProvider _onEditionContractProvider;
		Transform3D::OnEditionContract _transformEditionContract;
		Entity::OnCategoryEditionContract _categoryEditionContract;
		LifeCycle::DestructionContract _ownerDestructionContract;
		OnContextEditionContract _contextEditionContract;

		void _onContextEdition(EngineHeadless *oldContext, EngineHeadless *newContext);
		void _onOwnerDestruction();

	protected:
		explicit Collider(const std::string &name = "Unnamed collider");

		[[nodiscard]] CategoryMask getLayerMask() const noexcept override final;
		[[nodiscard]] CategoryMask getTagMask() const noexcept override final;

		// Concrete shapes supply world-space bounds; the base caches them.
		[[nodiscard]] virtual Geometry::AxisAlignedBox _computeBoundingBox() const = 0;

		// Call after committing a valid shape edition. The index is updated
		// before this collider's subscribers are notified.
		void _notifyEdition();

	public:
		~Collider() override;

		void attach(Entity *owner) override final;

		// Empty geometry has no world bounds and is not indexed.
		[[nodiscard]] virtual bool hasGeometry() const noexcept;
		[[nodiscard]] const Geometry::AxisAlignedBox &boundingBox() const override final;

		[[nodiscard]] OnEditionContract subscribeToEdition(OnEditionCallback callback);
	};
}
