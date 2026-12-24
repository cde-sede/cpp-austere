#ifndef ca_resources_process_basic_output_hpp
#define ca_resources_process_basic_output_hpp

#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/process/wait_status.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/string/basic_str.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PROCESS ------------------------------------------------------------

	namespace process {


		// -- BASIC OUTPUT ---------------------------------------------------

		/* @DOC What command::output gathered: how the child ended, and every byte of its standard
		   output and error, whatever they are (text is not checked), in memory from A. Clean up
		   with cleanup(). */
		template <ca::is_allocator A = ca::heap>
		class basic_output final {


			private:

				// -- private types ------------------------------------------

				using self = ca::process::basic_output<A>;


			public:

				// -- public types -------------------------------------------

				using string_type = ca::basic_str<char, A>;


			private:

				// -- private members ----------------------------------------

				ca::sys::wait_status _status;
				string_type _out;
				string_type _err;


			public:

				// -- public lifecycle ---------------------------------------

				basic_output(const ca::sys::wait_status status, string_type&& out, string_type&& err) noexcept
				: _status{status}, _out{ca::move(out)}, _err{ca::move(err)} {
				}

				basic_output(const self&) = delete;

				basic_output(self&& other) noexcept = default;


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&& other) noexcept -> self& = default;


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto status(void) const noexcept -> ca::sys::wait_status {
					return _status;
				}

				/* @DOC Whether the child exited with code 0. */
				[[nodiscard]] constexpr auto succeeded(void) const noexcept -> bool {
					return _status.succeeded();
				}

				/* @DOC The standard output; empty when command::set_out sent it elsewhere. */
				[[nodiscard]] constexpr auto out(void) noexcept -> string_type& {
					return _out;
				}

				[[nodiscard]] constexpr auto out(void) const noexcept -> const string_type& {
					return _out;
				}

				/* @DOC The standard error; empty when command::set_err sent it elsewhere. */
				[[nodiscard]] constexpr auto err(void) noexcept -> string_type& {
					return _err;
				}

				[[nodiscard]] constexpr auto err(void) const noexcept -> const string_type& {
					return _err;
				}


				// -- cleanup ------------------------------------------------

				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					auto out = _out.cleanup();
					auto err = _err.cleanup();
					return out ? err : out;
				}

		}; // class basic_output

	} // namespace process

} // namespace ca

#endif // ca_resources_process_basic_output_hpp
