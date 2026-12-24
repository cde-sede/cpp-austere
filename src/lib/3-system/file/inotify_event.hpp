#ifndef ca_system_file_inotify_event_hpp
#define ca_system_file_inotify_event_hpp

#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- INOTIFY EVENT --------------------------------------------------

		/* @DOC One event of an inotify descriptor: the watch it came through (-1 for overflowed), its
		   file_events bits, the cookie shared by the moved_from and moved_to of one rename (0
		   otherwise), and, in a watched directory, the entry's name, empty for the directory
		   itself. The name is a view into the buffer read, not NUL-terminated. */
		class inotify_event final {


			private:

				// -- private types ------------------------------------------

				using self = ca::sys::inotify_event;


				// -- private members ----------------------------------------

				int _watch;
				ca::u32 _events;
				ca::u32 _cookie;
				ca::sv::str _name;


			public:

				// -- public lifecycle ---------------------------------------

				constexpr inotify_event(const int watch, const ca::u32 events, const ca::u32 cookie, const ca::sv::str name) noexcept
				: _watch{watch}, _events{events}, _cookie{cookie}, _name{name} {
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto watch(void) const noexcept -> int {
					return _watch;
				}

				[[nodiscard]] constexpr auto events(void) const noexcept -> ca::u32 {
					return _events;
				}

				/* @DOC Whether it reports any of bits. */
				[[nodiscard]] constexpr auto has(const ca::u32 bits) const noexcept -> bool {
					return (_events & bits) != 0U;
				}

				[[nodiscard]] constexpr auto cookie(void) const noexcept -> ca::u32 {
					return _cookie;
				}

				[[nodiscard]] constexpr auto name(void) const noexcept -> ca::sv::str {
					return _name;
				}

		}; // class inotify_event

	} // namespace sys

} // namespace ca

#endif // ca_system_file_inotify_event_hpp
