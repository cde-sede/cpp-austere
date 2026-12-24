/* @DOC Performance: starting a ca::thread costs one allocation (the callable, room for the result
   and a trace, about 1.6 KiB) on top of sys::thread, whose clone and stack mapping dominate it.
   Running costs one context around the callable. Joining sleeps on the kernel's word for the
   thread, then moves the result out. An owner is 32 bytes on 64-bit targets. */
#ifndef ca_resources_thread_thread_hpp
#define ca_resources_thread_thread_hpp

#include "1-primitives/integers/i32.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/memory/is_trivially_relocatable.hpp"
#include "1-primitives/traits/decay.hpp"
#include "1-primitives/traits/is_reference.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/forward.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/impl/access.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/stop_source.hpp"
#include "3-system/thread/thread.hpp"
#include "3-system/time/impl/deadline_after.hpp"
#include "4-lifecycle/is_cleanable.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "6-resources/thread/impl/is_task.hpp"
#include "6-resources/thread/impl/take_outcome.hpp"
#include "6-resources/thread/impl/thread_packet.hpp"
#include "6-resources/thread/impl/thread_task.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	namespace impl {

		struct thread_access;

	} // namespace impl


	// -- THREAD -------------------------------------------------------------

	/* @DOC A thread and the R it will return, from ca::threads::start(f). The thread is a context of
	   its own (as ca::with): a trap f does not handle ends f, not the program, and becomes the
	   error join() returns, errc::not_recoverable or the error of the failed result accessed, with
	   the trap's reason, trace and backtrace; ca::ask passes it, so it is refused. An f returning
	   result<R> fails join() the same way. Move-only: join() or cleanup() before it goes, a live
	   one dropped leaks its stack and block while the thread runs on. */
	template <typename R = void, ca::is_allocator A = ca::heap>
	class thread final {


		private:

			// -- friends ----------------------------------------------------

			friend struct ca::impl::thread_access;


			// -- private types ----------------------------------------------

			using self   = ca::thread<R, A>;
			using packet = ca::impl::thread_packet<R>;


		public:

			// -- public types -----------------------------------------------

			using type           = R;
			using allocator_type = A;

			/* @DOC The same thread type over allocator B. */
			template <ca::is_allocator B>
			using rebind = ca::thread<R, B>;


			// -- public constants -------------------------------------------

			static constexpr bool TRIVIALLY_RELOCATABLE = ca::is_trivially_relocatable<A>;

			static constexpr ca::usz DEFAULT_STACK_SIZE = ca::sys::thread::DEFAULT_STACK_SIZE;


		private:

			// -- private members --------------------------------------------

			ca::sys::thread _thread;
			packet* _packet;
			[[no_unique_address]] A _allocator;


			// -- private lifecycle ------------------------------------------

			thread(ca::sys::thread&& started, packet* const shared, const A& allocator) noexcept
			: _thread{ca::move(started)}, _packet{shared}, _allocator{allocator} {
			}


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Not live: what moving, join() and cleanup() leave. */
			thread(void) noexcept requires ca::is_stateless_allocator<A>
			: _thread{}, _packet{nullptr}, _allocator{} {
			}

			/* @DOC Not live, with allocator. */
			explicit thread(const A& allocator) noexcept
			: _thread{}, _packet{nullptr}, _allocator{allocator} {
			}

			thread(const self&) = delete;

			thread(self&& other) noexcept
			: _thread{ca::move(other._thread)}, _packet{ca::exchange(other._packet, nullptr)}, _allocator{other._allocator} {
			}

			/* @DOC Starts function(), or function(ca::stop_token) for one taking the token
			   request_stop() sets, copied or moved into a block from allocator, in a new thread
			   with stack_size bytes of stack. The block is freed by this side, never by the thread:
			   allocator need not be thread-safe. On failure (the allocation, sys::thread::make)
			   function has been destroyed: resources needing cleanup() are better captured by
			   reference than moved in. */
			template <typename F>
			requires ca::impl::is_task<ca::decay<F>>
			[[nodiscard]] static auto make_in(const A& allocator, F&& function, const ca::usz stack_size = DEFAULT_STACK_SIZE) noexcept -> ca::result<self> {
				return self::_make(allocator, ca::forward<F>(function), stack_size, nullptr);
			}

			/* @DOC make_in over A{}. */
			template <typename F>
			requires ca::is_stateless_allocator<A> && ca::impl::is_task<ca::decay<F>>
			[[nodiscard]] static auto make(F&& function, const ca::usz stack_size = DEFAULT_STACK_SIZE) noexcept -> ca::result<self> {
				return self::make_in(A{}, ca::forward<F>(function), stack_size);
			}


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;

			/* @DOC Takes other's thread. Traps when this one is live: join() or cleanup() first. */
			auto operator=(self&& other) noexcept -> self& {

				if (this == &other)
					return *this;
				if (_packet != nullptr) [[unlikely]]
					ca::impl::assigned_over_an_uncleaned_object();
				   _thread = ca::move(other._thread);
				   _packet = ca::exchange(other._packet, nullptr);
				_allocator = other._allocator;
				return *this;
			}


			// -- accessors --------------------------------------------------

			/* @DOC Whether it was started and not joined yet. It may have ended. */
			[[nodiscard]] auto is_live(void) const noexcept -> bool {
				return _packet != nullptr;
			}

			/* @DOC Whether its function has ended, so that join() hardly waits; true when not live. */
			[[nodiscard]] auto is_finished(void) const noexcept -> bool {
				return _packet == nullptr || _packet->_ended.try_wait();
			}

			/* @DOC The kernel's id of the thread, 0 once it has ended. A live one only. */
			[[nodiscard]] auto id(void) const noexcept -> ca::i32 {
				return _thread.id();
			}


			// -- methods ----------------------------------------------------

			/* @DOC Asks its function to end early, through the ca::stop_token it takes; one that takes
			   none goes on. Does not wait: join() after. Whether this was the first request; false
			   when not live. */
			auto request_stop(void) noexcept -> bool {
				return _packet != nullptr && _packet->_stop->request_stop();
			}

			/* @DOC Waits for the thread's end, its thread_local destructors included, and returns
			   what it returned, or the error it failed with, whose trace becomes the calling
			   thread's (trace::import). Not live after. errc::invalid_argument when not live. A
			   thread does not join itself. */
			[[nodiscard]] auto join(void) noexcept -> ca::result<R> {
				return this->_join(true);
			}

			/* @DOC join(), giving up with errc::timed_out at deadline (sys::now(clock::monotonic)
			   nanoseconds): it is live then, to join again. */
			[[nodiscard]] auto join_until(const ca::i64 deadline) noexcept -> ca::result<R> {

				if (_packet != nullptr) {
					auto ended = _packet->_ended.wait_until(deadline);
					if (!ended)
						return ended.propagate();
				}
				return this->join();
			}

			/* @DOC join_until nanoseconds from now. */
			[[nodiscard]] auto join_for(const ca::i64 nanoseconds) noexcept -> ca::result<R> {
				return this->join_until(ca::sys::impl::deadline_after(nanoseconds));
			}

			/* @DOC join(), dropping the result, cleaned up when it is cleanable; fails as join() or
			   that cleanup. One not live succeeds. */
			[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

				if (_packet == nullptr)
					return {};
				auto returned = this->join();
				if (!returned)
					return returned.propagate();
				if constexpr (ca::is_cleanable<R>)
					return (*returned).cleanup();
				else
					return {};
			}

			/* @DOC Not available: a detached thread would have to free the stack it runs on. Using it
			   does not compile. */
			template <typename T = R>
			auto detach(void) noexcept -> void {
				static_assert(!ca::is_same<T, R>, "ca::thread::detach: not supported yet, keep the thread and join it");
			}


		private:

			// -- private methods --------------------------------------------

			/* @DOC make_in, the function's token of stop, a scope's, unless nullptr. */
			template <typename F>
			[[nodiscard]] static auto _make(const A& allocator, F&& function, const ca::usz stack_size, ca::stop_source* const stop) noexcept -> ca::result<self> {

				using function_type = ca::decay<F>;
				using task          = ca::impl::thread_task<function_type, R>;
				static_assert(!ca::is_reference<ca::impl::task_result<function_type>>, "ca::thread: the function returns a reference; return a value or a pointer");
				static_assert(ca::is_same<ca::impl::thread_value<function_type>, R>, "ca::thread<R>: the function returns neither R nor result<R>");

				auto block = allocator.allocate(sizeof(task), alignof(task));
				if (!block) [[unlikely]]
					return block.propagate();
				task* const started = ca::construct_at(static_cast<task*>(block->data()), ca::forward<F>(function));
				started->share_stop(stop);
				auto thread = ca::sys::thread::make(&task::run, started, stack_size);
				if (!thread) [[unlikely]] {
					ca::destroy_at(&started->_function());
					ca::impl::free_packet(allocator, started);
					return thread.propagate();
				}
				return self{ca::move(*thread), started, allocator};
			}

			/* @DOC join(); traced false leaves the calling thread's trace alone, the error then
			   carrying none. */
			[[nodiscard]] auto _join(const bool traced) noexcept -> ca::result<R> {

				if (_packet == nullptr) [[unlikely]]
					return ca::failure{ca::errc::invalid_argument};
				packet* const shared = ca::exchange(_packet, nullptr);
				const auto joined = _thread.join();
				if (!joined) [[unlikely]]
					return joined.propagate();
				return ca::impl::take_outcome<R>(_allocator, shared, traced);
			}

	}; // class thread

} // namespace ca

#endif // ca_resources_thread_thread_hpp
