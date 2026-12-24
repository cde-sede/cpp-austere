#ifndef ca_resources_thread_impl_pool_core_hpp
#define ca_resources_thread_impl_pool_core_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/executor/work.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/sync/condition.hpp"
#include "3-system/sync/mutex.hpp"
#include "3-system/thread/thread.hpp"
#include "6-resources/thread/impl/work_queue.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- POOL CORE ----------------------------------------------------------

	namespace impl {

		/* @DOC What the threads of a ca::thread_pool share, whatever its allocator: the queue, its
		   lock, and the threads themselves, in the same block right after it. */
		class pool_core final {


			private:

				// -- private types ------------------------------------------

				using self = ca::impl::pool_core;


				// -- private members ----------------------------------------

				ca::mutex _mutex;
				ca::condition _changed;
				ca::impl::work_queue _queue;
				bool _closing;
				ca::usz _size;
				ca::usz _capacity;
				ca::work* _last;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC No thread yet; room for capacity of them follows this object. */
				constexpr explicit pool_core(const ca::usz capacity) noexcept
				: _mutex{}, _changed{}, _queue{}, _closing{false}, _size{0U}, _capacity{capacity}, _last{nullptr} {
				}

				pool_core(const self&) = delete;

				/* @DOC The one of no thread, capacity 0: post runs the work in the calling thread
				   before it returns, as help does. */
				[[nodiscard]] static auto here(void) noexcept -> self&;


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC Threads. */
				[[nodiscard]] auto size(void) const noexcept -> ca::usz {
					return _size;
				}

				/* @DOC The bytes of a block for threads of them; true on overflow. */
				[[nodiscard]] static auto block_overflows(ca::usz& bytes, ca::usz threads) noexcept -> bool;

				/* @DOC The bytes of this block. */
				[[nodiscard]] auto block_size(void) const noexcept -> ca::usz;

				/* @DOC Whether the calling thread is one of pool's, which is compared only. */
				[[nodiscard]] static auto is_worker_of(const self* pool) noexcept -> bool;

				/* @DOC Works waiting. */
				[[nodiscard]] auto queued(void) noexcept -> ca::usz;


				// -- methods ------------------------------------------------

				/* @DOC Starts every thread; on failure those started have ended. */
				[[nodiscard]] auto open(ca::usz stack_size) noexcept -> ca::result<void>;

				/* @DOC The threads end once the queue is empty, the one that finds it so first running
				   last, not posted, when there is one; waits for them. The first join error. */
				[[nodiscard]] auto close(ca::work* last) noexcept -> ca::result<void>;

				auto post(ca::work& item) noexcept -> void;

				/* @DOC Runs item here when no thread has taken it yet; whether it did. The traps and
				   asks of item stay out of the calling thread's contexts. */
				[[nodiscard]] auto help(ca::work& item) noexcept -> bool;

				/* @DOC Takes item back when no thread has taken it yet; whether it did. */
				[[nodiscard]] auto withdraw(ca::work& item) noexcept -> bool;

				/* @DOC Cancels the works waiting now; how many. */
				auto cancel(void) noexcept -> ca::usz;


			private:

				// -- private methods ----------------------------------------

				[[nodiscard]] auto _threads(void) noexcept -> ca::sys::thread*;

				static auto _work(void* argument) noexcept -> void;

		}; // class pool_core

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_impl_pool_core_hpp
