#ifndef ca_system_net_send_hpp
#define ca_system_net_send_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- SEND -----------------------------------------------------------

		/* @DOC Writes up to all of bytes to connected socket fd; returns how many. What write does,
		   except that a peer that is gone is errc::broken_pipe and never a SIGPIPE. A nonblocking
		   socket whose buffer is full fails with errc::try_again; interrupted calls are
		   restarted. */
		[[nodiscard]] auto send(int fd, ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

	} // namespace sys

} // namespace ca

#endif // ca_system_net_send_hpp
