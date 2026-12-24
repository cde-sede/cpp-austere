#ifndef ca_resources_io_impl_async_state_hpp
#define ca_resources_io_impl_async_state_hpp

#include "1-primitives/coroutine/coroutine_handle.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		class reactor;


		// -- ASYNC STATE ----------------------------------------------------

		namespace impl {

			class async_wait;

			/* @DOC What every ca::io::async promise holds whatever its type: who awaits it, and the
			   root of its chain, the coroutine started on a reactor. The root's state is the
			   chain's: its reactor, the wait it is suspended on, whether it is running or
			   canceled. Lives in the frame, so it never moves. */
			class async_state { // final: ignore


				private:

					// -- friends --------------------------------------------

					friend class ca::io::impl::async_wait;


					// -- private types --------------------------------------

					using self = ca::io::impl::async_state;


					// -- private members ------------------------------------

					self* _root;
					ca::coroutine_handle<> _continuation;
					ca::io::reactor* _reactor;
					ca::io::impl::async_wait* _wait;
					bool _started;
					bool _done;
					bool _running;
					bool _canceled;
					bool _entered;
					bool _stops_reactor;


				protected:

					// -- protected lifecycle --------------------------------

					async_state(void) noexcept
					: _root{this}, _continuation{}, _reactor{nullptr}, _wait{nullptr}, _started{false}, _done{false}, _running{false}, _canceled{false}, _entered{false}, _stops_reactor{false} {
					}


				public:

					// -- public lifecycle -----------------------------------

					async_state(const self&) = delete;


					// -- assignment operators -------------------------------

					auto operator=(const self&) -> self& = delete;


					// -- accessors ------------------------------------------

					[[nodiscard]] auto is_started(void) const noexcept -> bool {
						return _started;
					}

					[[nodiscard]] auto is_done(void) const noexcept -> bool {
						return _done;
					}

					/* @DOC On a root: whether its chain is running now, or was when a trap left it. */
					[[nodiscard]] auto is_running(void) const noexcept -> bool {
						return _running;
					}

					/* @DOC The reactor the chain runs on. */
					[[nodiscard]] auto reactor(void) const noexcept -> ca::io::reactor& {
						return *_root->_reactor;
					}


					// -- methods --------------------------------------------

					/* @DOC Makes this the root of a chain on r and runs its coroutine until it first
					   suspends. */
					auto start(ca::coroutine_handle<> coroutine, ca::io::reactor& r) noexcept -> void;

					/* @DOC Runs coroutine, this state's, as the callee of caller, whose state is given;
					   whether it suspended. If so it resumes caller when it ends. A call rather than a
					   transfer: gcc makes those tail calls from -O2 only, and a loop awaiting
					   coroutines that never suspend would grow the stack below. */
					[[nodiscard]] auto enter(ca::coroutine_handle<> coroutine, ca::coroutine_handle<> caller, self& state) noexcept -> bool;

					/* @DOC The coroutine ended: what runs next, its caller when it is suspended, else
					   nothing. */
					[[nodiscard]] auto finish(void) noexcept -> ca::coroutine_handle<>;

					/* @DOC On a root: from now on every wait of the chain fails with errc::canceled, the
					   one it is suspended on first, which resumes it here. */
					auto cancel(void) noexcept -> void;

					/* @DOC On a root: whether its end stops the reactor. */
					auto stop_reactor_when_done(const bool stops) noexcept -> void {
						_stops_reactor = stops;
					}


				private:

					// -- private methods ------------------------------------

					auto _resume(ca::coroutine_handle<> coroutine) noexcept -> void;

			}; // class async_state

		} // namespace impl

	} // namespace io

} // namespace ca

#endif // ca_resources_io_impl_async_state_hpp
