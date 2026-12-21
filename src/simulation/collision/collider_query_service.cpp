#include "simulation/collision/spatial_query_services.hpp"

namespace spk
{
	std::size_t ColliderQueryService::count() const
	{
		return _index.size();
	}
}
