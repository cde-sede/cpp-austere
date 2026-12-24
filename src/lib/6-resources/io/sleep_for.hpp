#ifndef ca_resources_io_sleep_for_hpp
#define ca_resources_io_sleep_for_hpp

#include "1-primitives/integers/i64.hpp"
#include "6-resources/io/impl/sleep_awaiter.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		// -- SLEEP FOR ------------------------------------------------------

		/* @DOC In a ca::io::async: `co_await ca::io::sleep_for(delay)` waits delay nanoseconds, the
		   reactor running others meanwhile; 0 or less waits one round, after the descriptors
		   ready in it. A result<void>, errc::canceled when the coroutine is. */
		[[nodiscard]] inline auto sleep_for(const ca::i64 delay) noexcept -> ca::io::impl::sleep_awaiter {
			return ca::io::impl::sleep_awaiter{false, delay};
		}

	} // namespace io

} // namespace ca

#endif // ca_resources_io_sleep_for_hpp
