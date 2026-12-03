#include "engine/spatial_query_services.hpp"

#include <stdexcept>

namespace spk
{
	const Geometry::BVH &ColliderQueryService::_requireIndex() const
	{
		if (_index == nullptr)
		{
			throw std::logic_error("Engine service is no longer attached to a live engine");
		}
		return *_index;
	}

	std::size_t ColliderQueryService::count() const
	{
		return _requireIndex().size();
	}
}
