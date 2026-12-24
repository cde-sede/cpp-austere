#ifndef ca_system_process_write_no_signal_hpp
#define ca_system_process_write_no_signal_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- WRITE NO SIGNAL ------------------------------------------------

		/* @DOC sys::write, except that a pipe nobody reads any more is errc::broken_pipe and never a
		   SIGPIPE, whatever the process does with that signal (sys::send does it for sockets). The
		   signal is blocked in the calling thread during the call, and taken back when the write
		   raised it: three syscalls in all, four when the pipe is broken. One the caller had
		   blocked and pending stays pending. */
		[[nodiscard]] auto write_no_signal(int fd, ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

	} // namespace sys

} // namespace ca

#endif // ca_system_process_write_no_signal_hpp
