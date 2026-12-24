/* @DOC A coroutine that waits on a reactor, written as straight code: `co_await` in place of
   handlers and hand-kept state.

   Performance:
   - A call allocates one frame (ca::heap, or the allocator passed first): the coroutine's locals
     that live across a suspension, its promise (40 bytes and the result on x86-64) and 16 bytes to
     find the allocator again. The compiler may place the frame of a callee in its caller's.
   - Awaiting a coroutine is a call: one that ends without waiting returns like a function, so a
     loop of them uses constant stack in every build, and nested ones use stack until the first
     wait, as function calls do. One that waited hands control to its caller by symmetric
     transfer, a jump.
   - Waiting allocates nothing: the watch and the timer are in the frame, 128 bytes. Each ca::io::ready
     costs two epoll_ctl, one to watch and one to unwatch, so try the read or write first and
     await only on errc::try_again. ca::io::sleep_for costs no syscall but the clock's.
   - Resuming after an event walks nothing: the reactor calls the innermost coroutine directly,
     whatever the depth of the chain. */
#ifndef ca_resources_io_async_hpp
#define ca_resources_io_async_hpp

#include "1-primitives/coroutine/coroutine_handle.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/impl/access.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/is_cleanable.hpp"
#include "6-resources/io/impl/async_promise.hpp"
#include "6-resources/io/impl/async_state.hpp"
#include "6-resources/io/impl/async_wait.hpp"
#include "6-resources/io/reactor.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		// -- ASYNC ----------------------------------------------------------

		/* @DOC A coroutine returning a ca::result<T>, lazy and move-only. Its body ends with
		   `co_return value;` or `co_return ca::failure{error};` (`co_return ca::result<void>{};`
		   for void) and may await other asyncs, ca::io::ready, ca::io::sleep_for,
		   ca::io::sleep_until and ca::io::this_reactor.
		   - Calling it runs nothing. `co_await f()` from another async runs it to its end and gives
		     its result, freeing it; `co_await ca::move(job)` for one held in a variable.
		     f().run(r) runs it from ordinary code. start(r) runs it until it first
		     waits, the reactor's rounds then carry it on, and take() gives the result once
		     is_done().
		   - When its frame cannot be allocated, the call still returns: awaiting, starting or
		     running it fails with errc::out_of_memory.
		   - cancel() makes its waits fail with errc::canceled, so the body runs to its end by its
		     ordinary error paths and releases what it holds. Nothing is ever torn down half way.
		   - cleanup() cancels it when needed, then frees it. One neither awaited nor cleaned up
		     leaks.
		   - One never started never runs: what its parameters own by value is not released. Pass
		     owners by reference, or start it.
		   - A trap in the body leaves as from any handler of the reactor: for the innermost
		     context, around run(r) or reactor::run, or the program stops. The chain cannot be
		     resumed after: cleanup() of its root fails with errc::busy, and its frames leak. To
		     contain a trap, put the context in the body; ca::with takes a function, which cannot
		     co_await, so a context never spans a wait.
		   All of it on the reactor's thread. */
		template <typename T>
		class async final {


			private:

				// -- friends ------------------------------------------------

				friend class ca::io::impl::async_promise<T>;


				// -- private types ------------------------------------------

				using self = ca::io::async<T>;

				class awaiter final {


					private:

						// -- private types ----------------------------------

						using self = typename ca::io::async<T>::awaiter;


						// -- private members --------------------------------

						ca::io::async<T>& _callee;


					public:

						// -- public lifecycle -------------------------------

						explicit awaiter(ca::io::async<T>& callee) noexcept
						: _callee{callee} {
						}


						// -- methods ----------------------------------------

						[[nodiscard]] auto await_ready(void) const noexcept -> bool {
							return !_callee._coroutine || _callee._coroutine.promise().is_started();
						}

						template <ca::io::impl::is_async_promise P>
						[[nodiscard]] auto await_suspend(const ca::coroutine_handle<P> caller) const noexcept -> bool {
							return _callee._coroutine.promise().enter(_callee._coroutine, caller, caller.promise());
						}

						[[nodiscard]] auto await_resume(void) const noexcept -> ca::result<T> {

							auto result = _callee.take();
							if (_callee.is_done())
								static_cast<void>(_callee.cleanup());
							return result;
						}

				}; // class awaiter


			public:

				// -- public types -------------------------------------------

				using promise_type = ca::io::impl::async_promise<T>;
				using value_type   = T;


			private:

				// -- private members ----------------------------------------

				ca::coroutine_handle<promise_type> _coroutine;
				bool _unallocated;


				// -- private lifecycle --------------------------------------

				explicit async(const ca::coroutine_handle<promise_type> coroutine) noexcept
				: _coroutine{coroutine}, _unallocated{!coroutine} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC No coroutine: what moving and cleanup() leave. */
				async(void) noexcept
				: _coroutine{}, _unallocated{false} {
				}

				async(const self&) = delete;

				/* @DOC Takes other's coroutine, which may be started: it does not move. */
				async(self&& other) noexcept
				: _coroutine{ca::exchange(other._coroutine, nullptr)}, _unallocated{ca::exchange(other._unallocated, false)} {
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				/* @DOC Takes other's coroutine. Traps when this one holds one, its release being
				   fallible: cleanup() first. */
				auto operator=(self&& other) noexcept -> self& {

					if (this == &other)
						return *this;
					if (_coroutine) [[unlikely]]
						ca::impl::assigned_over_an_uncleaned_object();
					  _coroutine = ca::exchange(other._coroutine, nullptr);
					_unallocated = ca::exchange(other._unallocated, false);
					return *this;
				}


				// -- accessors ----------------------------------------------

				/* @DOC Whether it holds a coroutine, started or not, ended or not. */
				[[nodiscard]] auto is_live(void) const noexcept -> bool {
					return static_cast<bool>(_coroutine);
				}

				/* @DOC Whether start() or an await ran it. */
				[[nodiscard]] auto is_started(void) const noexcept -> bool {
					return _coroutine && _coroutine.promise().is_started();
				}

				/* @DOC Whether it ran to its end, so take() gives its result. */
				[[nodiscard]] auto is_done(void) const noexcept -> bool {
					return _coroutine && _coroutine.promise().is_done();
				}


				// -- operators ----------------------------------------------

				/* @DOC From an async coroutine: runs this one, not started yet, and gives its result.
				   errc::out_of_memory when its frame could not be allocated, errc::busy when start()
				   ran it and it has not ended (it stays as it is), errc::invalid_argument when it
				   holds no coroutine. */
				[[nodiscard]] auto operator co_await(void) && noexcept -> awaiter {
					return awaiter{*this};
				}


				// -- methods ------------------------------------------------

				/* @DOC Runs it on r until it first waits; r's rounds do the rest. r must outlive it.
				   errc::out_of_memory when its frame could not be allocated, errc::busy when already
				   started, errc::invalid_argument when it holds no coroutine. */
				[[nodiscard]] auto start(ca::io::reactor& r) noexcept -> ca::result<void> {

					if (!_coroutine) [[unlikely]]
						return ca::failure{this->_absence()};
					if (_coroutine.promise().is_started()) [[unlikely]]
						return ca::failure{ca::errc::busy};
					_coroutine.promise().start(_coroutine, r);
					return ca::result<void>{};
				}

				/* @DOC Starts it on r, runs r until it ends, frees it and gives its result: how ordinary
				   code calls a coroutine. Whatever else r has goes on meanwhile and stays when run
				   returns. When the reactor ends first (reactor::stop, or an error of its wait), it
				   is canceled and what it then returns is the result, the reactor's error in place
				   of its own. The errors of start(). errc::busy, canceled but still held, when it
				   cannot end: it waits on an awaitable of the program's own. Not from a handler or
				   coroutine of r. */
				[[nodiscard]] auto run(ca::io::reactor& r) noexcept -> ca::result<T> {

					const auto started = this->start(r);
					if (!started) [[unlikely]]
						return started.propagate();
					promise_type& promise = _coroutine.promise();
					ca::result<void> ran{};
					if (!promise.is_done()) {
						promise.stop_reactor_when_done(true);
						ran = r.run();
						promise.stop_reactor_when_done(false);
						promise.cancel();
					}
					if (!promise.is_done()) [[unlikely]]
						return ca::failure{ca::errc::busy};
					ca::result<T> result = this->take();
					static_cast<void>(this->cleanup());
					if (!ran && !result) [[unlikely]]
						return ran.propagate();
					return result;
				}

				/* @DOC Its waits fail with errc::canceled from now on: the one it is suspended on, whose
				   watch and timer are removed at once, resuming the body before cancel returns, then
				   every other at once, those made to clean up included. A body that ignores the
				   error and waits again in a loop never ends. From inside the coroutine it only marks
				   the waits to come. Nothing when not started or ended. */
				auto cancel(void) noexcept -> void {
					if (_coroutine)
						_coroutine.promise().cancel();
				}

				/* @DOC Its result, once. errc::busy when it has not ended, errc::out_of_memory when its
				   frame could not be allocated, errc::invalid_argument when it holds no coroutine or
				   the result was taken. */
				[[nodiscard]] auto take(void) noexcept -> ca::result<T> {

					if (!_coroutine) [[unlikely]]
						return ca::failure{this->_absence()};
					promise_type& promise = _coroutine.promise();
					if (!promise.is_done()) [[unlikely]]
						return ca::failure{ca::errc::busy};
					if (!promise._result) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					ca::result<T> result{ca::move(*promise._result)};
					promise._result.reset();
					return result;
				}

				/* @DOC Cancels it when started and not ended, then frees it, with a result not taken
				   (cleaned up when T is cleanable, whose failure is returned). errc::busy, nothing
				   freed, when it cannot end now: called from inside the coroutine, left by a trap,
				   or suspended on an awaitable of the program's own. Holding none succeeds. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					_unallocated = false;
					if (!_coroutine)
						return ca::result<void>{};
					promise_type& promise = _coroutine.promise();
					if (!promise.is_running())
						promise.cancel();
					if (promise.is_running() || (promise.is_started() && !promise.is_done())) [[unlikely]]
						return ca::failure{ca::errc::busy};
					ca::result<void> cleaned{};
					if constexpr (ca::is_cleanable<T>) {
						if (promise._result && *promise._result)
							cleaned = (**promise._result).cleanup();
					}
					_coroutine.destroy();
					_coroutine = ca::coroutine_handle<promise_type>{};
					return cleaned;
				}


			private:

				// -- private methods ----------------------------------------

				[[nodiscard]] auto _absence(void) const noexcept -> ca::error {
					return _unallocated ? ca::errc::out_of_memory : ca::errc::invalid_argument;
				}

		}; // class async

	} // namespace io

} // namespace ca

#endif // ca_resources_io_async_hpp
