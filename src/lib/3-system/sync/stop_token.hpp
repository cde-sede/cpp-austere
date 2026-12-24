#ifndef ca_system_sync_stop_token_hpp
#define ca_system_sync_stop_token_hpp

#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- STOP TOKEN ---------------------------------------------------------

	/* @DOC How a function learns that it is asked to end early: it reads requested() now and then,
	   and returns when true, with errc::canceled if its work is not done. Borrowed from a
	   ca::stop_source, which outlives it; copied freely, one pointer. A function given to a
	   thread or a job gets one when it takes a ca::stop_token. Nothing wakes a function that
	   sleeps: it waits with a timeout and reads the token in between. */
	class stop_token final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::stop_token;


			// -- private members --------------------------------------------

			const ca::atomic<bool>* _requested;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Of no source: never requested. */
			constexpr stop_token(void) noexcept
			: _requested{nullptr} {
			}

			/* @DOC Requested once flag is true, for a flag that is there already. */
			constexpr explicit stop_token(const ca::atomic<bool>& flag) noexcept
			: _requested{&flag} {
			}


			// -- accessors --------------------------------------------------

			/* @DOC Whether the source was asked to stop; what the asking thread wrote before is
			   visible then. One load. */
			[[nodiscard]] auto requested(void) const noexcept -> bool {
				return _requested != nullptr && _requested->load<ca::memory_order::acquire>();
			}

	}; // class stop_token

} // namespace ca

#endif // ca_system_sync_stop_token_hpp
