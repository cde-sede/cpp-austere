#ifndef ca_system_process_spawn_options_hpp
#define ca_system_process_spawn_options_hpp

#include "1-primitives/integers/i32.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "3-system/process/signal_set.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- SPAWN OPTIONS --------------------------------------------------

		/* @DOC What posix_spawn sets up in the child besides its descriptors (posix_spawnattr_t,
		   held by value: nothing to free). Default: nothing. */
		class spawn_options final {


			private:

				// -- private types ------------------------------------------

				using self = ca::sys::spawn_options;


				// -- private members ----------------------------------------

				ca::i32 _process_group;
				bool _sets_process_group;
				bool _sets_signal_mask;
				ca::sys::signal_set _signal_mask;


			public:

				// -- public lifecycle ---------------------------------------

				constexpr spawn_options(void) noexcept
				: _process_group{0}, _sets_process_group{false}, _sets_signal_mask{false}, _signal_mask{} {
				}


				// -- accessors ----------------------------------------------

				/* @DOC The group the child joins, when set: 0 for a new one it leads. */
				[[nodiscard]] constexpr auto process_group(void) const noexcept -> ca::optional<ca::i32> {

					if (!_sets_process_group)
						return ca::nullopt;
					return _process_group;
				}

				/* @DOC The signals the child starts with blocked, when set. */
				[[nodiscard]] constexpr auto signal_mask(void) const noexcept -> ca::optional<ca::sys::signal_set> {

					if (!_sets_signal_mask)
						return ca::nullopt;
					return _signal_mask;
				}


				// -- modifiers ----------------------------------------------

				/* @DOC The child joins process group group before it runs the program, as
				   setpgid(0, group) would: 0 makes a new group it leads, the way a shell starts
				   a job's first process. */
				constexpr auto set_process_group(const ca::i32 group) noexcept -> self& {

					     _process_group = group;
					_sets_process_group = true;
					return *this;
				}

				/* @DOC The child starts with the signals of mask blocked instead of those the calling
				   thread blocks: an empty set for a program that expects to be interruptible, when
				   this one takes its signals through sigwait. */
				constexpr auto set_signal_mask(const ca::sys::signal_set& mask) noexcept -> self& {

					     _signal_mask = mask;
					_sets_signal_mask = true;
					return *this;
				}

		}; // class spawn_options

	} // namespace sys

} // namespace ca

#endif // ca_system_process_spawn_options_hpp
