#pragma once

#include <string>

#include "design_pattern/contract_provider.hpp"
#include "engine/component3d.hpp"
#include "engine/transform3d.hpp"

namespace spk
{
	class Collider : public Component3D
	{
	public:
		using OnEditionContractProvider = ContractProvider<const Collider &>;
		using OnEditionCallback = OnEditionContractProvider::callback_type;
		using OnEditionContract = OnEditionContractProvider::Contract;

	private:
		OnEditionContractProvider _onEditionContractProvider;
		Transform3D::OnEditionContract _transformEditionContract;

	protected:
		explicit Collider(const std::string &name = "Unnamed collider");

		void _notifyEdition();

	public:
		// Abstract until the geometry contract is introduced.
		~Collider() override = 0;

		void attach(Entity *owner) override;

		[[nodiscard]] OnEditionContract subscribeToEdition(OnEditionCallback callback);
	};
}
