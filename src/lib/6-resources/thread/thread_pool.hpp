/* @DOC Performance: a pool is one block (its queue, its lock, 24 bytes per thread) and its threads.
   start costs one allocation (the callable, room for the result and for a trace, written only when
   the job fails: about 1.7 KiB until the join), a push under the lock and a syscall only when a
   thread sleeps; post allocates nothing. All the threads share one queue: jobs of a few
   microseconds or more are what it is for, shorter ones spend their time on its lock and are
   better grouped. Join sleeps on the job's own word. An owner is 8 bytes on 64-bit targets, a
   ca::job 16. */
#ifndef ca_resources_thread_thread_pool_hpp
#define ca_resources_thread_thread_pool_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/memory/is_trivially_relocatable.hpp"
#include "1-primitives/traits/decay.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/forward.hpp"
#include "2-vocabulary/executor/is_executor.hpp"
#include "2-vocabulary/executor/work.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/impl/access.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/machine/processor_count.hpp"
#include "3-system/thread/thread.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "6-resources/thread/impl/is_task.hpp"
#include "6-resources/thread/impl/pool_core.hpp"
#include "6-resources/thread/job.hpp"
#include "6-resources/thread/job_scope.hpp"
#include "6-resources/thread/scope.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	namespace impl {

		struct pool_access;

	} // namespace impl


	// -- THREAD POOL --------------------------------------------------------

	/* @DOC Threads started once that run the functions given to them, in the order given, as many at
	   a time as there are threads. start(f) returns a ca::job to join, scope(body) joins all that
	   body started, post(item) takes a ca::work (ca::is_executor). Any thread may call these, the
	   pool's own included. cleanup() runs what still waits, then ends the threads; cancel() first
	   drops it. Move-only, the threads never notice; a live one dropped leaks them. */
	template <ca::is_allocator A = ca::heap>
	class thread_pool final {


		private:

			// -- friends ----------------------------------------------------

			friend struct ca::impl::pool_access;


			// -- private types ----------------------------------------------

			using self = ca::thread_pool<A>;
			using core = ca::impl::pool_core;


		public:

			// -- public types -----------------------------------------------

			using allocator_type = A;

			/* @DOC The same pool type over allocator B. */
			template <ca::is_allocator B>
			using rebind = ca::thread_pool<B>;


			// -- public constants -------------------------------------------

			static constexpr bool TRIVIALLY_RELOCATABLE = ca::is_trivially_relocatable<A>;

			static constexpr ca::usz DEFAULT_STACK_SIZE = ca::sys::thread::DEFAULT_STACK_SIZE;


		private:

			// -- private members --------------------------------------------

			core* _core;
			[[no_unique_address]] A _allocator;


			// -- private lifecycle ------------------------------------------

			thread_pool(core* const opened, const A& allocator) noexcept
			: _core{opened}, _allocator{allocator} {
			}


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Not live: what moving and cleanup() leave. */
			thread_pool(void) noexcept requires ca::is_stateless_allocator<A>
			: _core{nullptr}, _allocator{} {
			}

			/* @DOC Not live, with allocator. */
			explicit thread_pool(const A& allocator) noexcept
			: _core{nullptr}, _allocator{allocator} {
			}

			thread_pool(const self&) = delete;

			thread_pool(self&& other) noexcept
			: _core{ca::exchange(other._core, nullptr)}, _allocator{other._allocator} {
			}

			/* @DOC Starts threads threads, by default one per processor, each with stack_size bytes of
			   stack; they inherit the signal mask. The pool's block and those of its jobs come from
			   allocator, in the threads that call start and join, never in the one that runs the
			   job: it needs to be thread-safe (ca::heap is) only when several do.
			   errc::invalid_argument for 0 threads, else the allocation or sys::thread::make
			   error, no thread left then. */
			[[nodiscard]] static auto make_in(const A& allocator, const ca::usz threads = ca::sys::processor_count(), const ca::usz stack_size = DEFAULT_STACK_SIZE) noexcept -> ca::result<self> {

				ca::usz bytes = 0U;
				if (threads == 0U || core::block_overflows(bytes, threads)) [[unlikely]]
					return ca::failure{ca::errc::invalid_argument};
				auto block = allocator.allocate(bytes, alignof(core));
				if (!block) [[unlikely]]
					return block.propagate();
				core* const made = ca::construct_at(static_cast<core*>(block->data()), threads);
				const auto opened = made->open(stack_size);
				if (!opened) [[unlikely]] {
					self::_free(allocator, made);
					return opened.propagate();
				}
				return self{made, allocator};
			}

			/* @DOC make_in over A{}. */
			[[nodiscard]] static auto make(const ca::usz threads = ca::sys::processor_count(), const ca::usz stack_size = DEFAULT_STACK_SIZE) noexcept -> ca::result<self>
			requires ca::is_stateless_allocator<A> {
				return self::make_in(A{}, threads, stack_size);
			}


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;

			/* @DOC Takes other's threads. Traps when this one is live: cleanup() first. */
			auto operator=(self&& other) noexcept -> self& {

				if (this == &other)
					return *this;
				if (_core != nullptr) [[unlikely]]
					ca::impl::assigned_over_an_uncleaned_object();
				     _core = ca::exchange(other._core, nullptr);
				_allocator = other._allocator;
				return *this;
			}


			// -- accessors --------------------------------------------------

			/* @DOC Whether make() started it and cleanup() has not ended it. */
			[[nodiscard]] auto is_live(void) const noexcept -> bool {
				return _core != nullptr;
			}

			/* @DOC Its threads; 0 when not live. */
			[[nodiscard]] auto size(void) const noexcept -> ca::usz {
				return _core == nullptr ? 0U : _core->size();
			}

			/* @DOC What waits for a thread now, jobs and posted works; stale once read. */
			[[nodiscard]] auto queued(void) const noexcept -> ca::usz {
				return _core == nullptr ? 0U : _core->queued();
			}


			// -- methods ----------------------------------------------------

			/* @DOC Runs function(), or function(ca::stop_token) for one taking the token
			   ca::job::request_stop sets, on one of the threads; returns its ca::job<R> for a
			   function returning R or result<R>. function is copied or moved into the job and destroyed when
			   it ended; what it captures by reference outlives the join. thread_local variables,
			   ca::io::out()'s buffer among them, are the thread's: they stay from one job to the
			   next, their destructors run at cleanup(). errc::invalid_argument when not live, or
			   the allocation error. */
			template <typename F>
			requires ca::impl::is_task<ca::decay<F>>
			[[nodiscard]] auto start(F&& function) noexcept -> ca::result<ca::impl::job_running<F, A>> {
				return ca::impl::job_access::start(_core, _allocator, ca::forward<F>(function));
			}

			/* @DOC body(ca::job_scope<A>&) in a context (ca::with), then a join of every job it
			   started, whatever ended it, as ca::threads::scope does for threads: the jobs may
			   borrow what lives outside body, not body's own variables. body runs in the calling
			   thread and returns void or result<void>. Fails with body's error, or the error of a
			   trap in it, else with the first failure among the jobs, in starting order. */
			template <typename F>
			requires ca::is_invocable<F&, ca::job_scope<A>&>
			[[nodiscard]] auto scope(F&& body) noexcept -> ca::result<void> {

				ca::job_scope<A> jobs = ca::impl::scope_access::make<ca::job_scope<A>>(_core, _allocator);
				return ca::impl::run_scope(jobs, body);
			}

			/* @DOC Runs item on one of the threads, allocating nothing. A trap in it stops the
			   program: it is no context, unlike a job. item stays alive until it has run.
			   errc::invalid_argument when not live, item not posted then. */
			[[nodiscard]] auto post(ca::work& item) noexcept -> ca::result<void> {

				if (_core == nullptr) [[unlikely]]
					return ca::failure{ca::errc::invalid_argument};
				_core->post(item);
				return {};
			}

			/* @DOC Takes back item, posted to this pool or to nothing, when no thread has started it:
			   true, and it will not run, on_canceled() not called either. False when it runs, has
			   run, or was not posted. */
			[[nodiscard]] auto withdraw(ca::work& item) noexcept -> bool {
				return _core != nullptr && _core->withdraw(item);
			}

			/* @DOC Drops what waits for a thread, returning how many: a job then fails its join with
			   errc::canceled, a work_item gets on_canceled(), both in the calling thread. What runs
			   goes on. */
			auto cancel(void) noexcept -> ca::usz {
				return _core == nullptr ? 0U : _core->cancel();
			}

			/* @DOC Lets the threads run what waits, what that starts included, then waits for their
			   end and frees the pool: not live after. Jobs not joined yet stay joinable. No other
			   thread is using the pool by then. errc::busy, nothing done, from one of its own
			   threads, which cannot wait for itself. One not live succeeds. */
			[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {
				return this->_close(nullptr);
			}


		private:

			// -- private methods --------------------------------------------

			/* @DOC cleanup(), one of the threads running last, not posted, once nothing waits. */
			[[nodiscard]] auto _close(ca::work* const last) noexcept -> ca::result<void> {

				if (_core == nullptr)
					return {};
				if (core::is_worker_of(_core)) [[unlikely]]
					return ca::failure{ca::errc::busy};
				core* const closing = ca::exchange(_core, nullptr);
				const auto closed = closing->close(last);
				self::_free(_allocator, closing);
				return closed;
			}

			static auto _free(const A& allocator, core* const ended) noexcept -> void {

				const ca::usz bytes = ended->block_size();
				ca::destroy_at(ended);
				allocator.deallocate(ca::allocation{ended, bytes}, alignof(core));
			}

	}; // class thread_pool

	static_assert(ca::is_executor<ca::thread_pool<>>);


	// -- POOL ACCESS --------------------------------------------------------

	namespace impl {

		struct pool_access final {

				using self = ca::impl::pool_access;

				/* @DOC nullptr when pool is not live. */
				template <typename A>
				[[nodiscard]] static auto core(const ca::thread_pool<A>& pool) noexcept -> ca::impl::pool_core* {
					return pool._core;
				}

				template <typename A>
				[[nodiscard]] static auto allocator(const ca::thread_pool<A>& pool) noexcept -> const A& {
					return pool._allocator;
				}

				/* @DOC pool.cleanup(), last run in a thread of the pool when nothing else waits. */
				template <typename A>
				[[nodiscard]] static auto close(ca::thread_pool<A>& pool, ca::work& last) noexcept -> ca::result<void> {
					return pool._close(&last);
				}

		}; // struct pool_access

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_thread_pool_hpp
