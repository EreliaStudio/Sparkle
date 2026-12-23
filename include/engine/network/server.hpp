#pragma once

#include "core/container/thread_safe_fifo.hpp"
#include "core/base/contract_provider.hpp"
#include "engine/network/constants.hpp"
#include "engine/network/message_dispatcher.hpp"
#include "engine/network/page_failure_limits.hpp"
#include "engine/network/transfer.hpp"
#include "engine/network/types.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace spk
{
	class Server
	{
	public:
		using MessageDispatcher = spk::MessageDispatcher<ReceivedMessage>;
		using MessageQueue = ThreadSafeFIFO<ReceivedMessage>;
		using TransferResults = std::unordered_map<ConnectionID, Transfer>;
		using StatusProvider = ContractProvider<Connection, Connection::Status, Connection::Error>;
		using StatusCallback = StatusProvider::callback_type;
		using StatusContract = StatusProvider::Contract;

		enum class StartBehaviour
		{
			Throw,
			Restart
		};

		enum class HandshakeTimeoutBehaviour
		{
			FutureAttemptsOnly
		};

		enum class OutgoingBudgetBehaviour
		{
			AccountReservedTransportStagesPreservingAccepted
		};

		enum class IncomingBudgetBehaviour
		{
			AccountPayloadAndMetadataPreservingAccepted
		};

		enum class SharedIncomingBudgetBehaviour
		{
			ShareAcrossSessionsPreservingAccepted
		};

		enum class PageSizeBehaviour
		{
			RespectNegotiatedLimit
		};

		enum class SendBehaviour
		{
			SynchronousAdmission
		};

		enum class EmptyAudienceBehaviour
		{
			ReturnEmpty
		};

		enum class MessageDispatchBehaviour
		{
			CallingThread
		};

	private:
		class Impl;
		std::unique_ptr<Impl> _impl;
		MessageQueue _messages;
		MessageDispatcher _messageDispatcher;
		StatusProvider _statusProvider;
		mutable std::mutex _connectionsMutex;
		std::unordered_map<ConnectionID, Connection> _connections;
		std::atomic_size_t _maxMessageBytes = Network::Constants::DefaultMaximumMessageBytes;

		void _publish(ReceivedMessage message);
		[[nodiscard]] std::vector<Connection> _snapshotConnections() const;
		void _notifyConnection(ConnectionID connection);
		void _notifyReady(ConnectionID connection);
		void _notifyDisconnection(ConnectionID connection, Connection::Error error);

	public:
		Server();
		~Server();

		Server(const Server &) = delete;
		Server(Server &&) = delete;
		Server &operator=(const Server &) = delete;
		Server &operator=(Server &&) = delete;

		[[nodiscard]] StatusContract subscribeToConnectionStatusChange(StatusCallback callback);
		[[nodiscard]] Connection connection(ConnectionID id) const;
		[[nodiscard]] ConnectionSet connections() const;
		[[nodiscard]] std::size_t maxMessageBytes() const noexcept;
		[[nodiscard]] bool isRunning() const noexcept;
		[[nodiscard]] std::uint16_t port() const noexcept;
		void start(std::uint16_t port, StartBehaviour behaviour = StartBehaviour::Throw);
		void stop();
		void setPageFailureLimits(PageFailureLimits limits);
		void setHandshakeTimeout(std::chrono::milliseconds timeout, HandshakeTimeoutBehaviour behaviour = HandshakeTimeoutBehaviour::FutureAttemptsOnly);
		void setIncomingTransferTimeout(std::chrono::milliseconds timeout);
		void setAcknowledgmentTimeout(std::chrono::milliseconds timeout);
		void setGlobalMaxQueuedBytes(std::size_t bytes, OutgoingBudgetBehaviour behaviour = OutgoingBudgetBehaviour::AccountReservedTransportStagesPreservingAccepted);
		void setMaxMessageBytes(std::size_t bytes);
		void setMaxIncomingBytes(std::size_t bytes, IncomingBudgetBehaviour behaviour = IncomingBudgetBehaviour::AccountPayloadAndMetadataPreservingAccepted);
		void setMaxPageBytes(std::size_t bytes, PageSizeBehaviour behaviour = PageSizeBehaviour::RespectNegotiatedLimit);
		void setGlobalMaxIncomingBytes(std::size_t bytes, SharedIncomingBudgetBehaviour behaviour = SharedIncomingBudgetBehaviour::ShareAcrossSessionsPreservingAccepted);
		Transfer sendTo(const Connection &connection, const Message &message, Message::Priority priority = Message::Priority::Normal, Connection::OverflowPolicy policy = Connection::OverflowPolicy::Reject, SendBehaviour behaviour = SendBehaviour::SynchronousAdmission);
		TransferResults sendTo(const ConnectionSet &connections, const Message &message, Message::Priority priority = Message::Priority::Normal, Connection::OverflowPolicy policy = Connection::OverflowPolicy::Reject, SendBehaviour behaviour = SendBehaviour::SynchronousAdmission);
		TransferResults sendToAll(const Message &message, Message::Priority priority = Message::Priority::Normal, Connection::OverflowPolicy policy = Connection::OverflowPolicy::Reject, SendBehaviour behaviour = SendBehaviour::SynchronousAdmission, EmptyAudienceBehaviour emptyAudience = EmptyAudienceBehaviour::ReturnEmpty);
		[[nodiscard]] MessageQueue &messages() noexcept;
		[[nodiscard]] MessageDispatcher &messageDispatcher() noexcept;
		void treatMessages(MessageDispatchBehaviour behaviour = MessageDispatchBehaviour::CallingThread);
	};
}
