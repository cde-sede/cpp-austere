#ifndef ca_resources_thread_thread_scope_hpp
#define ca_resources_thread_thread_scope_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/traits/decay.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/traits/is_void.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/forward.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "6-resources/thread/impl/thread_task.hpp"
#include "6-resources/thread/thread.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	namespace impl {

		struct scope_access;

		struct thread_access final {

				using self = ca::impl::thread_access;

				/* @DOC thread.join(); traced false leaves the calling thread's trace alone. */
				template <typename R, typename A>
				[[nodiscard]] static auto join(ca::thread<R, A>& thread, const bool traced) noexcept -> ca::result<R> {
					return thread._join(traced);
				}

		}; // struct thread_access

	} // namespace impl


	// -- THREAD SCOPE -------------------------------------------------------

	/* @DOC A group of threads joined together. start(f) adds one, f returning void or result<void>;
	   join() waits for all of them and fails with the first failure, in starting order.
	   ca::threads::scope(body) runs body over one and joins on every way out, a trap included;
	   made by hand, its owner calls join() or cleanup(). One thread at a time uses it. Neither
	   copyable nor movable. */
	template <ca::is_allocator A = ca::heap>
	class thread_scope final {


		private:

			// -- friends ----------------------------------------------------

			friend struct ca::impl::scope_access;


			// -- private types ----------------------------------------------

			using self = ca::thread_scope<A>;

			struct node final {
					using self = node;
					node* _next;
					ca::thread<void, A> _thread;
			}; // struct node


		public:

			// -- public types -----------------------------------------------

			using allocator_type = A;

			/* @DOC The same scope type over allocator B. */
			template <ca::is_allocator B>
			using rebind = ca::thread_scope<B>;


		private:

			// -- private members --------------------------------------------

			node* _first;
			node* _last;
			ca::usz _size;
			[[no_unique_address]] A _allocator;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC No thread. */
			thread_scope(void) noexcept requires ca::is_stateless_allocator<A>
			: _first{nullptr}, _last{nullptr}, _size{0U}, _allocator{} {
			}

			explicit thread_scope(const A& allocator) noexcept
			: _first{nullptr}, _last{nullptr}, _size{0U}, _allocator{allocator} {
			}

			thread_scope(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			/* @DOC Threads started and not joined. */
			[[nodiscard]] auto size(void) const noexcept -> ca::usz {
				return _size;
			}


			// -- methods ----------------------------------------------------

			/* @DOC Runs function(), returning void or result<void>, in a new thread of the scope; see
			   ca::thread::make_in. On failure the scope is as before. */
			template <typename F>
			requires ca::is_invocable<ca::decay<F>&>
			[[nodiscard]] auto start(F&& function, const ca::usz stack_size = ca::thread<void, A>::DEFAULT_STACK_SIZE) noexcept -> ca::result<void> {

				static_assert(ca::is_void<ca::impl::thread_value<ca::decay<F>>>, "ca::thread_scope: the function returns void or result<void>; store values through what it captures");
				auto block = _allocator.allocate(sizeof(node), alignof(node));
				if (!block) [[unlikely]]
					return block.propagate();
				auto started = ca::thread<void, A>::make_in(_allocator, ca::forward<F>(function), stack_size);
				if (!started) [[unlikely]] {
					_allocator.deallocate(block->with_size(sizeof(node)), alignof(node));
					return started.propagate();
				}
				node* const added = ca::construct_at(static_cast<node*>(block->data()), nullptr, ca::move(*started));
				(_last == nullptr ? _first : _last->_next) = added;
				_last = added;
				++_size;
				return {};
			}

			/* @DOC Waits for every thread, even after one failed; fails with the error of the first
			   started that failed, its trace now the calling thread's. Empty after, ready for more
			   threads. */
			[[nodiscard]] auto join(void) noexcept -> ca::result<void> {
				return this->_join(true);
			}

			/* @DOC join(). */
			[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {
				return this->join();
			}


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _join(const bool traced) noexcept -> ca::result<void> {

				ca::error first{};
				node* next = ca::exchange(_first, nullptr);
				_last = nullptr;
				_size = 0U;
				while (next != nullptr) {
					node* const joining = next;
					next = joining->_next;
					const auto joined = ca::impl::thread_access::join(joining->_thread, traced && first.ok());
					if (!joined && first.ok())
						first = joined.error();
					ca::destroy_at(joining);
					_allocator.deallocate(ca::allocation{joining, sizeof(node)}, alignof(node));
				}
				if (!first.ok())
					return ca::failure{first};
				return {};
			}

	}; // class thread_scope

} // namespace ca

#endif // ca_resources_thread_thread_scope_hpp
