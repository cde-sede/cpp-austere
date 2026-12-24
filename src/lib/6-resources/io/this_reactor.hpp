#ifndef ca_resources_io_this_reactor_hpp
#define ca_resources_io_this_reactor_hpp

#include "1-primitives/coroutine/coroutine_handle.hpp"
#include "6-resources/io/impl/async_wait.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		class reactor;


		// -- THIS REACTOR ---------------------------------------------------

		namespace impl {

			/* @DOC What ca::io::this_reactor returns, to await at once. */
			class reactor_awaiter final {


				private:

					// -- private types --------------------------------------

					using self = ca::io::impl::reactor_awaiter;


					// -- private members ------------------------------------

					ca::io::reactor* _reactor;


				public:

					// -- public lifecycle -----------------------------------

					constexpr reactor_awaiter(void) noexcept
					: _reactor{nullptr} {
					}


					// -- methods --------------------------------------------

					[[nodiscard]] constexpr auto await_ready(void) const noexcept -> bool {
						return false;
					}

					template <ca::io::impl::is_async_promise P>
					[[nodiscard]] auto await_suspend(const ca::coroutine_handle<P> coroutine) noexcept -> bool {

						_reactor = &coroutine.promise().reactor();
						return false;
					}

					[[nodiscard]] constexpr auto await_resume(void) const noexcept -> ca::io::reactor& {
						return *_reactor;
					}

			}; // class reactor_awaiter

		} // namespace impl


		/* @DOC In a ca::io::async: `co_await ca::io::this_reactor()` is the reactor it runs on, to
		   start others there. Never waits. */
		[[nodiscard]] constexpr auto this_reactor(void) noexcept -> ca::io::impl::reactor_awaiter {
			return ca::io::impl::reactor_awaiter{};
		}

	} // namespace io

} // namespace ca

#endif // ca_resources_io_this_reactor_hpp
