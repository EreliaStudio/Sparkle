#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <sstream>
#include <span>
#include <string>
#include <vector>

#include "sparkle_test/image_comparison.hpp"
#include "sparkle_test/open_gl_test_context.hpp"
#include "sparkle_test/paths.hpp"

namespace sparkle_test
{
	struct KeyframeComparisonOptions
	{
		ImageComparisonOptions image{};
		std::size_t maximumDifferentPixelsPerFrame = 0;
	};

	struct KeyframeComparisonResult
	{
		bool matches = false;
		std::size_t expectedKeyframes = 0;
		std::size_t actualKeyframes = 0;
		std::size_t missingReferences = 0;
		std::vector<std::size_t> differentPixels;
	};

	[[nodiscard]] inline std::string keyframeName(const std::string &name, int frameIndex)
	{
		char suffix[16]{};
		std::snprintf(suffix, sizeof(suffix), "_f%03d", frameIndex);
		return name + suffix;
	}

	[[nodiscard]] inline std::string keyframeDifferenceSummary(const KeyframeComparisonResult &result)
	{
		std::ostringstream summary;
		summary << "different pixels per keyframe:";
		for (std::size_t index = 0; index < result.differentPixels.size(); ++index)
		{
			summary << (index == 0 ? " " : ", ") << result.differentPixels[index];
		}
		return summary.str();
	}

	// Compares captured simulation frames against one PNG reference per keyframe.
	// Missing references and mismatches save the actual frame under the results
	// directory; successful comparisons leave no result artifacts behind.
	[[nodiscard]] inline KeyframeComparisonResult compareKeyframes(
		const std::filesystem::path &category,
		const std::string &name,
		const std::vector<FramebufferImage> &frames,
		std::span<const int> frameIndices,
		KeyframeComparisonOptions options = {})
	{
		KeyframeComparisonResult result;
		result.expectedKeyframes = frameIndices.size();
		result.actualKeyframes = frames.size();
		result.matches = result.expectedKeyframes == result.actualKeyframes;
		const std::size_t count = std::min(frames.size(), frameIndices.size());
		result.differentPixels.reserve(count);
		for (std::size_t index = 0; index < count; ++index)
		{
			const auto &frame = frames[index];
			const std::string key = keyframeName(name, frameIndices[index]);
			const auto expected = expectedImagePath(category, key);
			const auto actual = resultImagePath(category, key);
			const auto difference = resultImagePath(category, key + "_difference");
			if (!std::filesystem::exists(expected))
			{
				saveImagePng(actual, static_cast<int>(frame.size.x), static_cast<int>(frame.size.y), frame.pixels.data());
				++result.missingReferences;
				result.matches = false;
				result.differentPixels.push_back(std::numeric_limits<std::size_t>::max());
				continue;
			}
			const auto comparison = compareFramebufferImage(
				frame.pixels.data(),
				static_cast<int>(frame.size.x),
				static_cast<int>(frame.size.y),
				expected,
				actual,
				difference,
				options.image,
				false);
			result.differentPixels.push_back(comparison.differentPixelCount);
			const bool valid = comparison.differentPixelCount <= options.maximumDifferentPixelsPerFrame &&
							   comparison.actualWidth == comparison.expectedWidth &&
							   comparison.actualHeight == comparison.expectedHeight;
			if (!valid)
			{
				result.matches = false;
			}
		}
		return result;
	}
}
