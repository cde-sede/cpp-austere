#ifndef ca_system_process_impl_child_table_hpp
#define ca_system_process_impl_child_table_hpp

#include "1-primitives/integers/i32.hpp"
#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- CHILD TABLE ----------------------------------------------------

		/* @DOC The children of this process on Windows, which keeps no such list: from their start
		   until sys::waitpid takes their status. The handle held keeps the id from naming
		   another process. */
		namespace impl {

			/* @DOC Takes process, a handle to child id; the caller's still on failure. */
			[[nodiscard]] auto add_child(ca::i32 id, void* process) noexcept -> ca::result<void>;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_process_impl_child_table_hpp
