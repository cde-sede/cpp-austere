#ifndef ca_system_io_impl_pipe_end_hpp
#define ca_system_io_impl_pipe_end_hpp

#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- PIPE END -------------------------------------------------------

		/* @DOC Pipes of Windows. An anonymous one can neither be waited for nor used without
		   blocking, so these are named, under a name nobody else can open. An end of ours is
		   overlapped: a read of no bytes, which completes when there is something to read, tells
		   when it is readable; a nonblocking write goes on from a copy, and the end is writable
		   again when it is done. */
		namespace impl {

			struct pipe_handles final {
					using self = ca::sys::impl::pipe_handles;
					void* _read;
					void* _write;
			}; // struct pipe_handles

			/* @DOC A new pipe, neither handle inheritable, each overlapped only when asked: a program
			   given an end as a standard stream expects one that is not. */
			[[nodiscard]] auto open_pipe(bool overlapped_read, bool overlapped_write) noexcept -> ca::result<ca::sys::impl::pipe_handles>;

			/* @DOC A descriptor owning handle, an overlapped end; handle is closed on failure. */
			[[nodiscard]] auto adopt_pipe_end(void* handle, bool reads, bool nonblocking) noexcept -> ca::result<int>;

			/* @DOC The handle of pipe end fd, still its own; null when fd is none. */
			[[nodiscard]] auto pipe_handle(int fd) noexcept -> void*;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_io_impl_pipe_end_hpp
