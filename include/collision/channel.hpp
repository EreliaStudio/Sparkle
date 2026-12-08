#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "collision/constants.hpp"
#include "collision/shape_cast.hpp"
#include "design_pattern/contract_provider.hpp"

namespace spk
{
	class Collider;

	// IDs and names are snapshots, valid even after an element is detached.
	// Collider pointers are borrowed: callback recipients must not retain them.
	// Query results remain usable only while the referenced colliders live.
	// A destroyed callback participant has a null collider pointer.
	struct CollisionParticipant
	{
		const Collider *collider = nullptr;
		std::uint64_t colliderId = 0;
		std::uint64_t elementId = 0;
		std::string elementName;
		std::size_t geometryIndex = 0;
	};

	struct AABBHit
	{
		CollisionParticipant self;
		CollisionParticipant other;
		std::optional<ShapeCasting::Point> normal{};
		std::optional<double> penetrationDepth{};
		bool surfaceOnly = false;
	};

	using CollisionHit = AABBHit;

	namespace Collision
	{
		enum class Status
		{
			Entry,
			Exit
		};

		class Channel final
		{
		public:
			using Provider = ContractProvider<const CollisionHit &>;
			using Contract = Provider::Contract;
			using Callback = Provider::callback_type;

			[[nodiscard]] Contract subscribe(Status status, Callback callback)
			{
				return (status == Status::Entry ? _entry : _exit).subscribe(std::move(callback));
			}

			class Selection
			{
			private:
				Channel &_channel;
				std::uint64_t _elementId;

			public:
				Selection(Channel &channel, std::uint64_t elementId) :
					_channel(channel),
					_elementId(elementId)
				{
				}

				[[nodiscard]] Contract subscribe(Status status, Callback callback)
				{
					return _channel.subscribe(status, [id = _elementId, callback = std::move(callback)](const CollisionHit &hit) {
						if (hit.self.elementId == id)
						{
							callback(hit);
						}
					});
				}
			};

		private:
			friend class ::spk::Collider;
			Provider _entry;
			Provider _exit;

			void publish(Status status, const CollisionHit &hit)
			{
				(status == Status::Entry ? _entry : _exit).triggerAll(hit);
			}
		};
	}
}
