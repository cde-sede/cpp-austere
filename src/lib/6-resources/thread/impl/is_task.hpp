#ifndef ca_resources_thread_impl_is_task_hpp
#define ca_resources_thread_impl_is_task_hpp

#include "1-primitives/traits/invoke_result.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "3-system/sync/stop_token.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IS TASK ------------------------------------------------------------

	namespace impl {

		/* @DOC What a thread or a job runs: called with nothing, or, when it cannot be, with the
		   ca::stop_token of what runs it. */
		template <typename F>
		concept is_task = ca::is_invocable<F&> || ca::is_invocable<F&, ca::stop_token>;

		template <typename F>
		struct task_result_of final {
				using self = ca::impl::task_result_of<F>;
				using type = ca::invoke_result<F&, ca::stop_token>;
		}; // struct task_result_of

		template <typename F>
		requires ca::is_invocable<F&>
		struct task_result_of<F> final {
				using self = ca::impl::task_result_of<F>;
				using type = ca::invoke_result<F&>;
		}; // struct task_result_of

		/* @DOC What F returns, called so. */
		template <ca::impl::is_task F>
		using task_result = typename ca::impl::task_result_of<F>::type;

		/* @DOC Calls function as is_task says. */
		template <ca::impl::is_task F>
		auto run_task(F& function, const ca::stop_token stop) noexcept -> ca::impl::task_result<F> {

			if constexpr (ca::is_invocable<F&>)
				return function();
			else
				return function(stop);
		}

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_impl_is_task_hpp
