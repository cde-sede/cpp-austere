#ifndef ca_resources_thread_fresh_hpp
#define ca_resources_thread_fresh_hpp

#include "1-primitives/traits/decay.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/utility/forward.hpp"
#include "2-vocabulary/result.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "6-resources/thread/impl/is_task.hpp"
#include "6-resources/thread/is_launcher.hpp"
#include "6-resources/thread/scope.hpp"
#include "6-resources/thread/start.hpp"
#include "6-resources/thread/thread_scope.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- THREADS ------------------------------------------------------------

	namespace threads {


		// -- FRESH ----------------------------------------------------------

		/* @DOC The type of ca::threads::fresh. */
		class fresh_t final {


			private:

				// -- private types ------------------------------------------

				using self = ca::threads::fresh_t;


			public:

				// -- methods ------------------------------------------------

				/* @DOC ca::threads::start(function). */
				template <typename F>
				requires ca::impl::is_task<ca::decay<F>>
				[[nodiscard]] auto start(F&& function) const noexcept -> ca::result<ca::impl::thread_running<F>> {
					return ca::threads::start(ca::forward<F>(function));
				}

				/* @DOC ca::threads::scope(body). */
				template <typename F>
				requires ca::is_invocable<F&, ca::thread_scope<ca::heap>&>
				[[nodiscard]] auto scope(F&& body) const noexcept -> ca::result<void> {
					return ca::threads::scope(ca::forward<F>(body));
				}

		}; // class fresh_t


		/* @DOC The ca::is_launcher that starts a new thread for each function. */
		inline constexpr ca::threads::fresh_t fresh{};

		static_assert(ca::is_launcher<const ca::threads::fresh_t>);

	} // namespace threads

} // namespace ca

#endif // ca_resources_thread_fresh_hpp
