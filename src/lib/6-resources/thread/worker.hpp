#ifndef ca_resources_thread_worker_hpp
#define ca_resources_thread_worker_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/is_trivially_relocatable.hpp"
#include "1-primitives/traits/decay.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/forward.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/impl/access.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "6-resources/thread/impl/pool_core.hpp"
#include "6-resources/thread/impl/thread_task.hpp"
#include "6-resources/thread/impl/worker_call.hpp"
#include "6-resources/thread/job.hpp"
#include "6-resources/thread/thread_pool.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- WORKER -------------------------------------------------------------

	/* @DOC A thread and the T only it touches: make(build) starts the thread and builds the T in it,
	   start(f) has it call f(T&), one function at a time, in the order given, and cleanup() ends
	   the T there too. So T needs no lock, and may be bound to its thread. Any thread may start.
	   Functions share nothing else with the T: one keeping a reference to it breaks the rule.
	   Costs what a ca::thread_pool of one thread does, and the T's own block. Move-only; a live
	   one dropped leaks its thread. */
	template <typename T, ca::is_allocator A = ca::heap>
	class worker final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::worker<T, A>;


		public:

			// -- public types -----------------------------------------------

			using type           = T;
			using allocator_type = A;

			/* @DOC The same worker type over allocator B. */
			template <ca::is_allocator B>
			using rebind = ca::worker<T, B>;


			// -- public constants -------------------------------------------

			static constexpr bool TRIVIALLY_RELOCATABLE = ca::is_trivially_relocatable<A>;

			static constexpr ca::usz DEFAULT_STACK_SIZE = ca::thread_pool<A>::DEFAULT_STACK_SIZE;


		private:

			// -- private members --------------------------------------------

			ca::thread_pool<A> _pool;
			ca::job<void, A> _end;
			T* _value;
			[[no_unique_address]] A _allocator;


			// -- private lifecycle ------------------------------------------

			worker(ca::thread_pool<A>&& pool, ca::job<void, A>&& end, T* const value, const A& allocator) noexcept
			: _pool{ca::move(pool)}, _end{ca::move(end)}, _value{value}, _allocator{allocator} {
			}


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Not live: what moving and cleanup() leave. */
			worker(void) noexcept requires ca::is_stateless_allocator<A>
			: _pool{}, _end{}, _value{nullptr}, _allocator{} {
			}

			/* @DOC Not live, with allocator. */
			explicit worker(const A& allocator) noexcept
			: _pool{allocator}, _end{allocator}, _value{nullptr}, _allocator{allocator} {
			}

			worker(const self&) = delete;

			worker(self&& other) noexcept
			: _pool{ca::move(other._pool)}, _end{ca::move(other._end)}, _value{ca::exchange(other._value, nullptr)}, _allocator{other._allocator} {
			}

			/* @DOC Starts a thread with stack_size bytes of stack and waits for it to call build(),
			   which returns the T or a result<T>, moved into place. Blocks come from allocator, in
			   the threads calling make_in, start, join and cleanup, never in the worker's. Fails
			   with build's error, or the error of a trap in it, no thread left then; or with the
			   allocation or thread error. */
			template <typename F>
			requires ca::is_invocable<ca::decay<F>&>
			[[nodiscard]] static auto make_in(const A& allocator, F&& build, const ca::usz stack_size = DEFAULT_STACK_SIZE) noexcept -> ca::result<self> {

				using build_type = ca::decay<F>;
				static_assert(ca::is_same<ca::impl::thread_value<build_type>, T>, "ca::worker<T>: build returns neither T nor result<T>");

				auto pool = ca::thread_pool<A>::make_in(allocator, 1U, stack_size);
				if (!pool) [[unlikely]]
					return pool.propagate();
				auto made = self::_make(allocator, *pool, ca::forward<F>(build));
				if (!made) [[unlikely]]
					static_cast<void>(pool->cleanup());
				return made;
			}

			/* @DOC make_in over A{}. */
			template <typename F>
			requires ca::is_stateless_allocator<A> && ca::is_invocable<ca::decay<F>&>
			[[nodiscard]] static auto make(F&& build, const ca::usz stack_size = DEFAULT_STACK_SIZE) noexcept -> ca::result<self> {
				return self::make_in(A{}, ca::forward<F>(build), stack_size);
			}


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;

			/* @DOC Takes other's thread. Traps when this one is live: cleanup() first. */
			auto operator=(self&& other) noexcept -> self& {

				if (this == &other)
					return *this;
				if (_value != nullptr) [[unlikely]]
					ca::impl::assigned_over_an_uncleaned_object();
				     _pool = ca::move(other._pool);
				      _end = ca::move(other._end);
				    _value = ca::exchange(other._value, nullptr);
				_allocator = other._allocator;
				return *this;
			}


			// -- accessors --------------------------------------------------

			/* @DOC Whether make() started it and cleanup() has not ended it. */
			[[nodiscard]] auto is_live(void) const noexcept -> bool {
				return _value != nullptr;
			}

			/* @DOC Functions waiting for the thread; stale once read. */
			[[nodiscard]] auto queued(void) const noexcept -> ca::usz {
				return _pool.queued();
			}


			// -- methods ----------------------------------------------------

			/* @DOC Has the thread call function(T&), or function(T&, ca::stop_token) for one taking a
			   token; returns its ca::job<R>, to join, as ca::thread_pool::start does. A failure or
			   a trap ends the function, not the worker, the T as it left it. A function of the
			   worker may start others, and join them: one not begun then runs inside the join, on
			   the same T. */
			template <typename F>
			requires ca::impl::is_worker_call<ca::decay<F>, T>
			[[nodiscard]] auto start(F&& function) noexcept -> ca::result<ca::impl::job_running<ca::impl::worker_call<ca::decay<F>, T>, A>> {
				return _pool.start(ca::impl::worker_call<ca::decay<F>, T>{ca::forward<F>(function), _value});
			}

			/* @DOC Drops the functions still waiting, returning how many; see
			   ca::thread_pool::cancel. */
			auto cancel(void) noexcept -> ca::usz {
				return _pool.cancel();
			}

			/* @DOC Lets the thread call what waits, then clean up, when it is cleanable, and destroy
			   the T; waits for its end. Fails with the error of that cleanup. Not live after; no
			   other thread is using the worker by then. errc::busy, nothing done, from the worker's
			   own thread. One not live succeeds. */
			[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

				if (_value == nullptr)
					return {};
				if (ca::impl::pool_core::is_worker_of(ca::impl::pool_access::core(_pool))) [[unlikely]]
					return ca::failure{ca::errc::busy};
				const auto closed = ca::impl::pool_access::close(_pool, ca::impl::job_access::work(_end));
				const auto ended = _end.join();
				self::_free(_allocator, ca::exchange(_value, nullptr));
				return ended ? closed : ended;
			}


		private:

			// -- private methods --------------------------------------------

			/* @DOC The worker over pool, moved from on success only. */
			template <typename F>
			[[nodiscard]] static auto _make(const A& allocator, ca::thread_pool<A>& pool, F&& build) noexcept -> ca::result<self> {

				auto block = allocator.allocate(sizeof(T), alignof(T));
				if (!block) [[unlikely]]
					return block.propagate();
				T* const value = static_cast<T*>(block->data());
				auto end = ca::impl::job_access::prepare(ca::impl::pool_access::core(pool), allocator, ca::impl::worker_end<T>{value});
				if (!end) [[unlikely]] {
					self::_free(allocator, value);
					return end.propagate();
				}
				auto building = pool.start(ca::impl::worker_build<ca::decay<F>, T>{ca::forward<F>(build), value});
				auto built = building ? building->join() : ca::result<void>{building.propagate()};
				if (!built) [[unlikely]] {
					ca::impl::job_access::drop(*end);
					self::_free(allocator, value);
					return built.propagate();
				}
				return self{ca::move(pool), ca::move(*end), value, allocator};
			}

			static auto _free(const A& allocator, T* const value) noexcept -> void {
				allocator.deallocate(ca::allocation{value, sizeof(T)}, alignof(T));
			}

	}; // class worker

} // namespace ca

#endif // ca_resources_thread_worker_hpp
