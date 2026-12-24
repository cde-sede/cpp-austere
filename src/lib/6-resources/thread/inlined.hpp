#ifndef ca_resources_thread_inlined_hpp
#define ca_resources_thread_inlined_hpp

#include "1-primitives/traits/decay.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/utility/forward.hpp"
#include "2-vocabulary/result.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "6-resources/thread/impl/is_task.hpp"
#include "6-resources/thread/impl/pool_core.hpp"
#include "6-resources/thread/is_launcher.hpp"
#include "6-resources/thread/job.hpp"
#include "6-resources/thread/job_scope.hpp"
#include "6-resources/thread/scope.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- THREADS ------------------------------------------------------------

	namespace threads {


		// -- INLINED --------------------------------------------------------

		/* @DOC The type of ca::threads::inlined. */
		class inlined_t final {


			private:

				// -- private types ------------------------------------------

				using self = ca::threads::inlined_t;


			public:

				// -- methods ------------------------------------------------

				/* @DOC Runs function to its end, then returns its ca::job, finished. As in a pool, its
				   traps and errors wait for the join, and ca::ask in it reaches no context of the
				   caller. The allocation error, function not called then. */
				template <typename F>
				requires ca::impl::is_task<ca::decay<F>>
				[[nodiscard]] auto start(F&& function) const noexcept -> ca::result<ca::impl::job_running<F, ca::heap>> {
					return ca::impl::job_access::start(&ca::impl::pool_core::here(), ca::heap{}, ca::forward<F>(function));
				}

				/* @DOC ca::thread_pool::scope, each function run by the start that gives it. */
				template <typename F>
				requires ca::is_invocable<F&, ca::job_scope<ca::heap>&>
				[[nodiscard]] auto scope(F&& body) const noexcept -> ca::result<void> {

					ca::job_scope<ca::heap> jobs = ca::impl::scope_access::make<ca::job_scope<ca::heap>>(&ca::impl::pool_core::here(), ca::heap{});
					return ca::impl::run_scope(jobs, body);
				}

		}; // class inlined_t


		/* @DOC The ca::is_launcher that starts no thread: each function runs at once in the calling
		   one, in order. For tests, debugging, and work too small to share. Functions that wait
		   for one another do not fit it. ca::parallel takes it too. */
		inline constexpr ca::threads::inlined_t inlined{};

		static_assert(ca::is_launcher<const ca::threads::inlined_t>);

	} // namespace threads

} // namespace ca

#endif // ca_resources_thread_inlined_hpp
