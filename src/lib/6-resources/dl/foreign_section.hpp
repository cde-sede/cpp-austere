/* @DOC ca::dl::foreign_section: a run of dl::foreign_call with the signals blocked once for
   all of them. */
#ifndef ca_resources_dl_foreign_section_hpp
#define ca_resources_dl_foreign_section_hpp

#include "1-primitives/debug/trap.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/result.hpp"
#include "6-resources/dl/impl/foreign.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DL -----------------------------------------------------------------

	namespace dl {


		namespace impl {

			[[noreturn, gnu::cold, gnu::noinline]] inline auto assigned_over_open_foreign_section(void) noexcept -> void {
				ca::trap();
			}

		} // namespace impl


		// -- FOREIGN SECTION ------------------------------------------------

		/* @DOC While one is open, dl::foreign_call no longer blocks and restores the signal mask
		   around each call: make() blocks the thread's signals (all but 32 and 33) and
		   cleanup() puts back the mask they had, so a call costs the two thread pointer
		   switches alone. For code making many calls in a row, a frame's drawing: the
		   thread's signals wait until cleanup(), ca's own code in between included. They
		   nest: the mask comes back when the last one open is cleaned up. Opened and cleaned
		   up on the thread that may call foreign code, it traps on another; nothing happens
		   in a program libc started, where calls are plain. A section never cleaned up
		   leaves the signals blocked. */
		class foreign_section final {


			private:

				// -- private types ------------------------------------------

				using self = ca::dl::foreign_section;


				// -- private members ----------------------------------------

				bool _open;


				// -- private lifecycle --------------------------------------

				constexpr explicit foreign_section(const bool open) noexcept
				: _open{open} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC Not open. */
				constexpr foreign_section(void) noexcept
				: _open{false} {
				}

				foreign_section(const self&) = delete;

				constexpr foreign_section(self&& other) noexcept
				: _open{ca::exchange(other._open, false)} {
				}

				/* @DOC Opens one: blocks the calling thread's signals unless a section is open
				   already. Traps on a thread that may not call foreign code. */
				[[nodiscard]] static auto make(void) noexcept -> self {

					ca::dl::impl::foreign_hold();
					return self{true};
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				/* @DOC Takes other's section. Traps when this one is still open: cleanup() first. */
				auto operator=(self&& other) noexcept -> self& {

					if (this == &other)
						return *this;
					if (_open) [[unlikely]]
						ca::dl::impl::assigned_over_open_foreign_section();
					_open = ca::exchange(other._open, false);
					return *this;
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto is_open(void) const noexcept -> bool {
					return _open;
				}


				// -- methods ------------------------------------------------

				/* @DOC Closes it: the last section open puts the signal mask back, and what
				   was sent meanwhile is delivered. Never fails; nothing when not open. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					if (ca::exchange(_open, false))
						ca::dl::impl::foreign_release();
					return ca::result<void>{};
				}

		}; // class foreign_section

	} // namespace dl

} // namespace ca

#endif // ca_resources_dl_foreign_section_hpp
