#ifndef ca_primitives_coroutine_suspend_always_hpp
#define ca_primitives_coroutine_suspend_always_hpp

#include "1-primitives/coroutine/coroutine_handle.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SUSPEND ALWAYS -----------------------------------------------------

	/* @DOC An awaitable that always suspends: `co_await ca::suspend_always{}` returns to the
	   resumer. A lazy coroutine's initial_suspend, a generator's yield. */
	struct suspend_always final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::suspend_always;


		public:

			// -- methods ----------------------------------------------------

			[[nodiscard]] constexpr auto await_ready(void) const noexcept -> bool {
				return false;
			}

			constexpr auto await_suspend(const ca::coroutine_handle<>) const noexcept -> void {
			}

			constexpr auto await_resume(void) const noexcept -> void {
			}

	}; // struct suspend_always

} // namespace ca

#endif // ca_primitives_coroutine_suspend_always_hpp
