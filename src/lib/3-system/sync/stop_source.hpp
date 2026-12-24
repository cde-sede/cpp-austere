#ifndef ca_system_sync_stop_source_hpp
#define ca_system_sync_stop_source_hpp

#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "3-system/sync/stop_token.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- STOP SOURCE --------------------------------------------------------

	/* @DOC Asks the functions holding its tokens to end early: a flag, any thread sets it. Threads,
	   jobs and their scopes have their own (request_stop()); this one is for other groups.
	   Outlives its tokens. Trivially destructible, neither copyable nor movable. */
	class stop_source final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::stop_source;


			// -- private members --------------------------------------------

			ca::atomic<bool> _requested;


		public:

			// -- public lifecycle -------------------------------------------

			constexpr stop_source(void) noexcept
			: _requested{false} {
			}

			stop_source(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			[[nodiscard]] constexpr auto token(void) const noexcept -> ca::stop_token {
				return ca::stop_token{_requested};
			}

			[[nodiscard]] auto requested(void) const noexcept -> bool {
				return this->token().requested();
			}


			// -- methods ----------------------------------------------------

			/* @DOC Asks; whether this call was the first to. */
			auto request_stop(void) noexcept -> bool {
				return !_requested.exchange<ca::memory_order::acq_rel>(true);
			}

			/* @DOC Not requested again, for a new group: no function holds a token by then. */
			auto reset(void) noexcept -> void {
				_requested.store<ca::memory_order::relaxed>(false);
			}

	}; // class stop_source

} // namespace ca

#endif // ca_system_sync_stop_source_hpp
