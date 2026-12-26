#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace spk::Network
{
	struct Constants
	{
		static constexpr std::size_t PageFailureMinimumPages = 2;
		static constexpr std::size_t PageFailureMinimumBytes = 128u * 1024u;
		static constexpr auto PageFailureWindow = std::chrono::seconds(60);
		static constexpr std::size_t PageFailureConsecutiveFailures = 10;
		static constexpr std::size_t FrameHeaderSize = 32;
		static constexpr std::uint16_t ProtocolVersion = 4;
		static constexpr std::uint16_t PageFrameKind = 1;
		static constexpr std::size_t PageMetadataSize = 24;
		static constexpr std::size_t DefaultMaximumPageBytes = 64u * 1024u;
		static constexpr std::size_t MaximumSupportedPageBytes = 1024u * 1024u;
		static constexpr std::uint32_t MaximumPayloadSize = 32u * 1024u * 1024u;
		static constexpr std::size_t DefaultMaximumMessageBytes = 128u * 1024u * 1024u;
		static constexpr std::size_t DefaultMaximumPendingBytes = 64u * 1024u * 1024u;
		static constexpr std::size_t DefaultMaximumIncompleteBytes = 512u * 1024u * 1024u;
		static constexpr auto DefaultReassemblyTimeout = std::chrono::seconds(60);
	};
}
