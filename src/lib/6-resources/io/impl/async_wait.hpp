#ifndef ca_resources_io_impl_async_wait_hpp
#define ca_resources_io_impl_async_wait_hpp

#include "1-primitives/coroutine/coroutine_handle.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/traits/is_base_of.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/result.hpp"
#include "6-resources/io/impl/async_state.hpp"
#include "6-resources/io/impl/timer_node.hpp"
#include "6-resources/io/impl/watch_node.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		// -- ASYNC WAIT -----------------------------------------------------

		namespace impl {

			/* @DOC A coroutine of a ca::io::async chain, by its promise: the only ones that may await
			   the reactor. */
			template <typename P>
			concept is_async_promise = ca::is_base_of<ca::io::impl::async_state, P>;

			/* @DOC The state of a coroutine suspended on its reactor: a watch, a timer or both, in the
			   coroutine's frame, so waiting allocates nothing. Whichever comes first (the event,
			   the deadline, a cancellation) unregisters both, then resumes the coroutine once. */
			class async_wait : private ca::io::impl::watch_node, private ca::io::impl::timer_node { // final: ignore


				private:

					// -- friends --------------------------------------------

					friend class ca::io::impl::async_state;


					// -- private types --------------------------------------

					using self = ca::io::impl::async_wait;


					// -- private members ------------------------------------

					ca::io::impl::async_state* _chain;
					ca::coroutine_handle<> _coroutine;
					ca::i64 _nanoseconds;
					int _descriptor;
					ca::u32 _wanted;
					ca::u32 _ready;
					ca::error _failure;
					bool _watches;
					bool _timed;
					bool _absolute;
					bool _failed;


				protected:

					// -- protected lifecycle --------------------------------

					/* @DOC Until descriptor is ready for wanted, or, when timed, nanoseconds have
					   passed. */
					async_wait(int descriptor, ca::u32 wanted, bool timed, ca::i64 nanoseconds) noexcept;

					/* @DOC For nanoseconds, or, when absolute, until the monotonic clock reads them. */
					async_wait(bool absolute, ca::i64 nanoseconds) noexcept;


				public:

					// -- public lifecycle -----------------------------------

					async_wait(const self&) = delete;


					// -- assignment operators -------------------------------

					auto operator=(const self&) -> self& = delete;


					// -- methods --------------------------------------------

					[[nodiscard]] constexpr auto await_ready(void) const noexcept -> bool {
						return false;
					}

					template <ca::io::impl::is_async_promise P>
					[[nodiscard]] auto await_suspend(const ca::coroutine_handle<P> coroutine) noexcept -> bool {
						return this->_begin(coroutine.promise(), coroutine);
					}


				protected:

					// -- protected methods ----------------------------------

					/* @DOC The events that came, or the wait's error. */
					[[nodiscard]] auto _outcome(void) const noexcept -> ca::result<ca::u32>;


				private:

					// -- private methods ------------------------------------

					[[nodiscard]] auto _begin(ca::io::impl::async_state& state, ca::coroutine_handle<> coroutine) noexcept -> bool;

					auto _end(void) noexcept -> void;

					auto _fail(ca::error error) noexcept -> void;

					static auto _on_event(ca::io::impl::watch_node& node, ca::io::reactor& r, ca::u32 events) noexcept -> void;

					static auto _on_deadline(ca::io::impl::timer_node& node, ca::io::reactor& r) noexcept -> void;

			}; // class async_wait

		} // namespace impl

	} // namespace io

} // namespace ca

#endif // ca_resources_io_impl_async_wait_hpp
