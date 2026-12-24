#ifndef ca_resources_io_ready_hpp
#define ca_resources_io_ready_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/result.hpp"
#include "6-resources/io/impl/async_wait.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		// -- READY ----------------------------------------------------------

		namespace impl {

			/* @DOC What ca::io::ready returns, to await at once. */
			class ready_awaiter final : public ca::io::impl::async_wait {


				private:

					// -- private types --------------------------------------

					using self = ca::io::impl::ready_awaiter;


				public:

					// -- public lifecycle -----------------------------------

					ready_awaiter(const int fd, const ca::u32 interest, const bool timed, const ca::i64 timeout) noexcept
					: ca::io::impl::async_wait{fd, interest, timed, timeout} {
					}


					// -- methods --------------------------------------------

					[[nodiscard]] auto await_resume(void) const noexcept -> ca::result<ca::u32> {
						return this->_outcome();
					}

			}; // class ready_awaiter

		} // namespace impl


		/* @DOC In a ca::io::async: `co_await ca::io::ready(fd, interest)` waits until fd is ready for
		   some of interest (ca::io::interest::readable, writable) and gives which, a result<u32>.
		   An error or hangup on fd counts as ready for all of it: the next read or write tells;
		   interest::none waits for that alone, and gives 0.
		   With timeout, in nanoseconds, errc::timed_out when nothing came by then; an event of the
		   same round wins. errc::canceled when the coroutine is; the errors of reactor::watch:
		   errc::exists when another coroutine or watcher waits on fd in this reactor (dup it),
		   errc::not_permitted for a regular file. fd stays open meanwhile: cancel before closing
		   it. */
		[[nodiscard]] inline auto ready(const int fd, const ca::u32 interest) noexcept -> ca::io::impl::ready_awaiter {
			return ca::io::impl::ready_awaiter{fd, interest, false, 0};
		}

		[[nodiscard]] inline auto ready(const int fd, const ca::u32 interest, const ca::i64 timeout) noexcept -> ca::io::impl::ready_awaiter {
			return ca::io::impl::ready_awaiter{fd, interest, true, timeout};
		}

	} // namespace io

} // namespace ca

#endif // ca_resources_io_ready_hpp
