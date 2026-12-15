#ifndef ca_primitives_coroutine_suspend_never_hpp
#define ca_primitives_coroutine_suspend_never_hpp

#include "1-primitives/coroutine/coroutine_handle.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SUSPEND NEVER ------------------------------------------------------

	/* @DOC An awaitable that never suspends: an eager coroutine's initial_suspend, or the
	   final_suspend of one whose frame frees itself when it ends. */
	struct suspend_never final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::suspend_never;


		public:

			// -- methods ----------------------------------------------------

			[[nodiscard]] constexpr auto await_ready(void) const noexcept -> bool {
				return true;
			}

			constexpr auto await_suspend(const ca::coroutine_handle<>) const noexcept -> void {
			}

			constexpr auto await_resume(void) const noexcept -> void {
			}

	}; // struct suspend_never

} // namespace ca

#endif // ca_primitives_coroutine_suspend_never_hpp
