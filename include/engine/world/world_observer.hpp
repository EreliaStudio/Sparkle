#pragma once

#include "core/base/contract_provider.hpp"
#include "core/math/vector3.hpp"
#include "engine/ecs3d/component3d.hpp"
#include "engine/ecs/registry.hpp"
#include "engine/world/chunk_interest.hpp"

namespace spk::World
{
	class WorldObserver : public Component3D,
						  public Registry<WorldObserver, Simulation *>::Object
	{
	public:
		using InterestEditionProvider = ContractProvider<const WorldObserver &>;
		using InterestEditionCallback = InterestEditionProvider::callback_type;
		using InterestEditionContract = InterestEditionProvider::Contract;

	private:
		ChunkInterest _interest;
		InterestEditionProvider _interestEditionProvider;

	public:
		explicit WorldObserver(ChunkInterest interest = ChunkInterest{});

		[[nodiscard]] const ChunkInterest &interest() const noexcept;
		void setInterest(ChunkInterest interest);

		[[nodiscard]] Vector3 worldPosition() const;
		[[nodiscard]] InterestEditionContract subscribeToInterestEdition(InterestEditionCallback callback);
	};
}
