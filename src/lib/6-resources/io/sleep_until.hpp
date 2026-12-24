#ifndef ca_resources_io_sleep_until_hpp
#define ca_resources_io_sleep_until_hpp

#include "1-primitives/integers/i64.hpp"
#include "6-resources/io/impl/sleep_awaiter.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		// -- SLEEP UNTIL ----------------------------------------------------

		/* @DOC In a ca::io::async: `co_await ca::io::sleep_until(deadline)` waits until
		   sys::now(clock::monotonic) reaches deadline, in nanoseconds. A result<void>,
		   errc::canceled when the coroutine is. */
		[[nodiscard]] inline auto sleep_until(const ca::i64 deadline) noexcept -> ca::io::impl::sleep_awaiter {
			return ca::io::impl::sleep_awaiter{true, deadline};
		}

	} // namespace io

} // namespace ca

#endif // ca_resources_io_sleep_until_hpp
