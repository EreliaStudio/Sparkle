#include "core/runtime/logger.hpp"

#include "core/base/exception.hpp"

namespace spk
{
	void logException(std::exception_ptr failure, std::string_view context, std::source_location location) noexcept
	{
		if (!failure)
		{
			return;
		}
		try
		{
			std::rethrow_exception(failure);
		} catch (const std::exception &exception)
		{
			SPK_LOG_LOCATED(Error, location) << context << ": " << exception.what() << std::endl;
		} catch (...)
		{
			SPK_LOG_LOCATED(Error, location) << context << ": unknown error (unexpected exception type)" << std::endl;
		}
	}
}
