#pragma once

#include "core/container/thread_safe_fifo.hpp"
#include "engine/network/types.hpp"

namespace spk
{
	class Node
	{
	public:
		using OutgoingQueue = ThreadSafeFIFO<OutgoingMessage>;

		virtual ~Node() = default;

		virtual void receive(ReceivedMessage message) = 0;
		[[nodiscard]] virtual OutgoingQueue &outgoing() = 0;
	};
}
