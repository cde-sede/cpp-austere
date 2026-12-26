#ifndef ca_system_io_impl_event_counter_hpp
#define ca_system_io_impl_event_counter_hpp

#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- EVENT COUNTER --------------------------------------------------

		namespace impl {

			/* @DOC What sys::eventfd gives on Windows: a counter and the events that follow it. */
			[[nodiscard]] auto open_event_counter(ca::u32 initial, bool nonblocking) noexcept -> ca::result<int>;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_io_impl_event_counter_hpp
