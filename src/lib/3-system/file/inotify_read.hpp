#ifndef ca_system_file_inotify_read_hpp
#define ca_system_file_inotify_read_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "3-system/file/inotify_events.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- INOTIFY READ ---------------------------------------------------

		/* @DOC A buffer that holds any one event: its header and a name of 255 bytes. */
		inline constexpr ca::usz inotify_minimum_buffer = 272U;

		/* @DOC Reads the queued events that fit whole in buffer, at least inotify_minimum_buffer
		   bytes (errc::invalid_argument otherwise); they stay valid as long as buffer is. With none
		   queued it waits, or, nonblocking, fails with errc::try_again; interrupted calls are
		   restarted. */
		[[nodiscard]] auto inotify_read(int fd, ca::span<ca::byte> buffer) noexcept -> ca::result<ca::sys::inotify_events>;

	} // namespace sys

} // namespace ca

#endif // ca_system_file_inotify_read_hpp
