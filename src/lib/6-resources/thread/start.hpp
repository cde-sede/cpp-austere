#ifndef ca_resources_thread_start_hpp
#define ca_resources_thread_start_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/decay.hpp"
#include "1-primitives/utility/forward.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/thread/thread.hpp"
#include "4-lifecycle/memory/allocator_of.hpp"
#include "4-lifecycle/memory/as_allocator.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator_source.hpp"
#include "6-resources/thread/impl/is_task.hpp"
#include "6-resources/thread/impl/thread_task.hpp"
#include "6-resources/thread/thread.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- THREADS ------------------------------------------------------------

	namespace impl {

		/* @DOC The thread type start gives for function F. */
		template <typename F, typename A = ca::heap>
		using thread_running = ca::thread<ca::impl::thread_value<ca::decay<F>>, A>;

	} // namespace impl


	/* @DOC Starting threads: start and start_in for one ca::thread<R>, scope and scope_in for
	   threads that all end before the call does. */
	namespace threads {


		// -- START ----------------------------------------------------------

		/* @DOC Runs function(), or function(ca::stop_token) for one taking a token, in a new thread;
		   returns its owner, a ca::thread<R> for a function returning R or result<R>. function is
		   copied or moved into the thread; what it captures by reference outlives the join. See
		   ca::thread::make_in for failures. */
		template <typename F>
		requires ca::impl::is_task<ca::decay<F>>
		[[nodiscard]] auto start(F&& function, const ca::usz stack_size = ca::sys::thread::DEFAULT_STACK_SIZE) noexcept -> ca::result<ca::impl::thread_running<F>> {
			return ca::impl::thread_running<F>::make(ca::forward<F>(function), stack_size);
		}

		/* @DOC start, the thread's block coming from source, an allocator or a resource (an arena),
		   used by the calling thread and the one that joins only. */
		template <ca::is_allocator_source S, typename F>
		requires ca::impl::is_task<ca::decay<F>>
		[[nodiscard]] auto start_in(S&& source, F&& function, const ca::usz stack_size = ca::sys::thread::DEFAULT_STACK_SIZE) noexcept -> ca::result<ca::impl::thread_running<F, ca::allocator_of<S>>> {
			return ca::impl::thread_running<F, ca::allocator_of<S>>::make_in(ca::as_allocator(ca::forward<S>(source)), ca::forward<F>(function), stack_size);
		}

	} // namespace threads

} // namespace ca

#endif // ca_resources_thread_start_hpp
