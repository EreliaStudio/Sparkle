#pragma once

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

		// Geometry must reflect the edition before notification: boundingBox()
		// is sampled for the spatial index before subscribers are called.
		void _notifyEdition();

	public:
		~Collider() override;

		void attach(Entity *owner) override;

		[[nodiscard]] OnEditionContract subscribeToEdition(OnEditionCallback callback);
	};
}
