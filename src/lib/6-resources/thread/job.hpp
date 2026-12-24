#ifndef ca_resources_thread_job_hpp
#define ca_resources_thread_job_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/is_trivially_relocatable.hpp"
#include "1-primitives/traits/decay.hpp"
#include "1-primitives/traits/is_reference.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/forward.hpp"
#include "2-vocabulary/executor/work.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/impl/access.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/stop_source.hpp"
#include "3-system/time/impl/deadline_after.hpp"
#include "4-lifecycle/is_cleanable.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "6-resources/thread/impl/is_task.hpp"
#include "6-resources/thread/impl/job_packet.hpp"
#include "6-resources/thread/impl/pool_core.hpp"
#include "6-resources/thread/impl/take_outcome.hpp"
#include "6-resources/thread/impl/thread_task.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	namespace impl {

		struct job_access;

	} // namespace impl


	// -- JOB ----------------------------------------------------------------

	/* @DOC A function given to a ca::thread_pool and the R it will return, from pool.start(f): what
	   ca::thread<R> is to a thread. It is a context of its own: a trap in f ends f, not the pool's
	   thread nor the program, and becomes the error join() returns. Move-only: join() or
	   cleanup() before it goes, a live one dropped leaks its block. */
	template <typename R = void, ca::is_allocator A = ca::heap>
	class job final {


		private:

			// -- friends ----------------------------------------------------

			friend struct ca::impl::job_access;


			// -- private types ----------------------------------------------

			using self   = ca::job<R, A>;
			using packet = ca::impl::job_packet<R>;


		public:

			// -- public types -----------------------------------------------

			using type           = R;
			using allocator_type = A;

			/* @DOC The same job type over allocator B. */
			template <ca::is_allocator B>
			using rebind = ca::job<R, B>;


			// -- public constants -------------------------------------------

			static constexpr bool TRIVIALLY_RELOCATABLE = ca::is_trivially_relocatable<A>;


		private:

			// -- private members --------------------------------------------

			ca::impl::pool_core* _pool;
			packet* _packet;
			[[no_unique_address]] A _allocator;


			// -- private lifecycle ------------------------------------------

			job(ca::impl::pool_core* const pool, packet* const shared, const A& allocator) noexcept
			: _pool{pool}, _packet{shared}, _allocator{allocator} {
			}


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Not live: what moving, join() and cleanup() leave. */
			job(void) noexcept requires ca::is_stateless_allocator<A>
			: _pool{nullptr}, _packet{nullptr}, _allocator{} {
			}

			/* @DOC Not live, with allocator. */
			explicit job(const A& allocator) noexcept
			: _pool{nullptr}, _packet{nullptr}, _allocator{allocator} {
			}

			job(const self&) = delete;

			job(self&& other) noexcept
			: _pool{other._pool}, _packet{ca::exchange(other._packet, nullptr)}, _allocator{other._allocator} {
			}


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;

			/* @DOC Takes other's job. Traps when this one is live: join() or cleanup() first. */
			auto operator=(self&& other) noexcept -> self& {

				if (this == &other)
					return *this;
				if (_packet != nullptr) [[unlikely]]
					ca::impl::assigned_over_an_uncleaned_object();
				     _pool = other._pool;
				   _packet = ca::exchange(other._packet, nullptr);
				_allocator = other._allocator;
				return *this;
			}


			// -- accessors --------------------------------------------------

			/* @DOC Whether it was started and not joined yet. It may have ended. */
			[[nodiscard]] auto is_live(void) const noexcept -> bool {
				return _packet != nullptr;
			}

			/* @DOC Whether its function has ended, or was canceled, so that join() does not wait; true
			   when not live. */
			[[nodiscard]] auto is_finished(void) const noexcept -> bool {
				return _packet == nullptr || _packet->_ended.try_wait();
			}


			// -- methods ----------------------------------------------------

			/* @DOC Asks its function to end early, through the ca::stop_token it takes; one that takes
			   none goes on, and one still waiting runs, its token set. Does not wait: join() after.
			   Whether this was the first request; false when not live. */
			auto request_stop(void) noexcept -> bool {
				return _packet != nullptr && _packet->_stop->request_stop();
			}

			/* @DOC Waits for the function's end and returns what it returned, or the error it failed
			   with, whose trace becomes the calling thread's (trace::import); errc::canceled when
			   the pool dropped it (thread_pool::cancel). Called from a thread of the same pool
			   while the job still waits for one, it runs it there: jobs may join the jobs they
			   start, however few the threads. Not live after. errc::invalid_argument when not
			   live. */
			[[nodiscard]] auto join(void) noexcept -> ca::result<R> {
				return this->_join(true);
			}

			/* @DOC join(), giving up with errc::timed_out at deadline (sys::now(clock::monotonic)
			   nanoseconds): it is live then, to join again. Never runs the job itself. */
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


		private:

			// -- private methods --------------------------------------------

			/* @DOC join(); traced false leaves the calling thread's trace alone, the error then
			   carrying none. Once the job has ended the pool may be gone: only its address is used
			   until the calling thread is known to be one of its own. */
			[[nodiscard]] auto _join(const bool traced) noexcept -> ca::result<R> {

				if (_packet == nullptr) [[unlikely]]
					return ca::failure{ca::errc::invalid_argument};
				packet* const shared = ca::exchange(_packet, nullptr);
				if (!shared->_ended.try_wait()) {
					if (!ca::impl::pool_core::is_worker_of(_pool) || !_pool->help(*shared))
						shared->_ended.wait();
				}
				return ca::impl::take_outcome<R>(_allocator, shared, traced);
			}

	}; // class job


	// -- JOB ACCESS ---------------------------------------------------------

	namespace impl {

		/* @DOC The job type of a function F over allocator A. */
		template <typename F, typename A>
		using job_running = ca::job<ca::impl::thread_value<ca::decay<F>>, A>;

		struct job_access final {

				using self = ca::impl::job_access;

				/* @DOC Puts function in a block from allocator and posts it to pool, its token of stop,
				   a scope's, unless nullptr. */
				template <typename F, ca::is_allocator A>
				[[nodiscard]] static auto start(ca::impl::pool_core* const pool, const A& allocator, F&& function, ca::stop_source* const stop = nullptr) noexcept -> ca::result<ca::impl::job_running<F, A>> {

					auto prepared = self::prepare(pool, allocator, ca::forward<F>(function), stop);
					if (prepared) [[likely]]
						pool->post(self::work(*prepared));
					return prepared;
				}

				/* @DOC start without the post: work(job) is to be run or canceled before the join. */
				template <typename F, ca::is_allocator A>
				[[nodiscard]] static auto prepare(ca::impl::pool_core* const pool, const A& allocator, F&& function, ca::stop_source* const stop = nullptr) noexcept -> ca::result<ca::impl::job_running<F, A>> {

					using function_type = ca::decay<F>;
					using value         = ca::impl::thread_value<function_type>;
					using task          = ca::impl::job_task<function_type, value>;
					static_assert(!ca::is_reference<ca::impl::task_result<function_type>>, "ca::thread_pool: the function returns a reference; return a value or a pointer");

					if (pool == nullptr) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					auto block = allocator.allocate(sizeof(task), alignof(task));
					if (!block) [[unlikely]]
						return block.propagate();
					task* const started = ca::construct_at(static_cast<task*>(block->data()), ca::forward<F>(function), &ca::impl::job_packet<value>::template dispatch<task>);
					started->share_stop(stop);
					return ca::impl::job_running<F, A>{pool, started, allocator};
				}

				template <typename R, typename A>
				[[nodiscard]] static auto work(ca::job<R, A>& job) noexcept -> ca::work& {
					return *job._packet;
				}

				/* @DOC Frees a prepared job that was not posted, its function destroyed, not called. */
				template <typename R, typename A>
				static auto drop(ca::job<R, A>& job) noexcept -> void {

					self::work(job).cancel();
					static_cast<void>(job._join(false));
				}

				template <typename R, typename A>
				[[nodiscard]] static auto release(ca::job<R, A>& job) noexcept -> ca::impl::job_packet<R>* {
					return ca::exchange(job._packet, nullptr);
				}

				/* @DOC Joins the job release gave shared from. */
				template <typename R, typename A>
				[[nodiscard]] static auto join(ca::impl::pool_core* const pool, ca::impl::job_packet<R>* const shared, const A& allocator, const bool traced) noexcept -> ca::result<R> {
					return ca::job<R, A>{pool, shared, allocator}._join(traced);
				}

		}; // struct job_access

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_job_hpp
