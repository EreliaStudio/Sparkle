#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "sparkle_test/image_comparison.hpp"
#include "sparkle_test/open_gl_test_context.hpp"

namespace sparkle_test
{
	struct GifComparisonOptions
	{
		ImageComparisonOptions image{};
		std::uint32_t frameDelayMs = 100;
		std::size_t maximumDifferentPixelsPerFrame = 150;
	};

	struct GifComparisonResult
	{
		bool matches = false;
		std::size_t expectedFrames = 0;
		std::size_t actualFrames = 0;
		std::vector<std::size_t> differentPixels;
	};

	// Visual preview encoder. Uses a fixed 3-3-2 palette; comparison always
	// evaluates the original RGBA frames against the decoded reference instead.
	void saveAnimationGif(
		const std::vector<FramebufferImage> &frames,
		const std::filesystem::path &destination,
		std::uint32_t frameDelayMs = 100);

	// Exactly one expected .gif is checked into the repository. Decoded frames
	// are compared in memory; the actual GIF and per-frame diagnostics are only
	// written when the reference is missing or the animation differs.
	[[nodiscard]] GifComparisonResult compareAnimationGif(
		const std::vector<FramebufferImage> &actualFrames,
		const std::filesystem::path &expectedGif,
		const std::filesystem::path &actualGif,
		const std::filesystem::path &diagnosticDirectory,
		GifComparisonOptions options = {});
}
