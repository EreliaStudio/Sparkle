#include "engine/collision/spatial_query_services.hpp"

namespace spk
{
	std::size_t ColliderBroadPhaseService::count() const
	{
		return _index.size();
	}
}
