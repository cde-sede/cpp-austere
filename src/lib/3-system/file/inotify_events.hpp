#ifndef ca_system_file_inotify_events_hpp
#define ca_system_file_inotify_events_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/span.hpp"
#include "3-system/file/inotify_event.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- INOTIFY EVENTS -------------------------------------------------

		/* @DOC The events one inotify_read left in its buffer, taken in order with next(). Each
		   event has its own length, checked against the bytes read: a cut one ends the sequence
		   instead of being read past its end. Bytes of any alignment. */
		class inotify_events final {


			private:

				// -- private types ------------------------------------------

				using self = ca::sys::inotify_events;


				// -- private members ----------------------------------------

				ca::span<const ca::byte> _bytes;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC Over bytes as read from an inotify descriptor, borrowed. */
				constexpr explicit inotify_events(const ca::span<const ca::byte> bytes) noexcept
				: _bytes{bytes} {
				}


				// -- accessors ----------------------------------------------

				/* @DOC Bytes not taken yet. */
				[[nodiscard]] constexpr auto left(void) const noexcept -> ca::usz {
					return _bytes.size();
				}


				// -- methods ------------------------------------------------

				/* @DOC Takes the next event, or nothing at the end. */
				[[nodiscard]] auto next(void) noexcept -> ca::optional<ca::sys::inotify_event>;

		}; // class inotify_events

	} // namespace sys

} // namespace ca

#endif // ca_system_file_inotify_events_hpp
