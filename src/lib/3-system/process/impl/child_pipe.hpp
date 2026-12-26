#ifndef ca_system_process_impl_child_pipe_hpp
#define ca_system_process_impl_child_pipe_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/io/pipe_ends.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- CHILD PIPE -----------------------------------------------------

		namespace impl {

			/* @DOC A close-on-exec pipe whose read end (is_input) or write end becomes a standard stream
			   of a child. sys::pipe, except on Windows, where a handle is made for calls that
			   wait or for calls that do not, and a program expects the former. */
			[[nodiscard]] auto child_pipe(bool is_input) noexcept -> ca::result<ca::sys::pipe_ends>;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_process_impl_child_pipe_hpp
