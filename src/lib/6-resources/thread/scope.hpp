#ifndef ca_resources_thread_scope_hpp
#define ca_resources_thread_scope_hpp

#include "1-primitives/traits/is_invocable.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/result.hpp"
#include "4-lifecycle/memory/allocator_of.hpp"
#include "4-lifecycle/memory/as_allocator.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator_source.hpp"
#include "4-lifecycle/with.hpp"
#include "6-resources/thread/thread_scope.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- THREADS ------------------------------------------------------------

	namespace impl {

		struct scope_access final {

				using self = ca::impl::scope_access;

				/* @DOC Asks the threads of scope, a ca::thread_scope, or the jobs of a ca::job_scope,
				   to stop and joins them, the calling thread's trace left alone. */
				template <typename S>
				static auto abandon(S& scope) noexcept -> void {

					scope.request_stop();
					static_cast<void>(scope._join(false));
				}

				/* @DOC The empty S, a ca::job_scope, of a pool. */
				template <typename S, typename... Args>
				[[nodiscard]] static auto make(const Args&... args) noexcept -> S {
					return S{args...};
				}

		}; // struct scope_access

		template <typename S, typename F>
		[[nodiscard]] auto run_scope(S& scope, F& body) noexcept -> ca::result<void> {

			ca::result<void> joined{};
			const auto ran = ca::with(
				[&scope, &body](void) noexcept -> decltype(auto) {
					return body(scope);
				},
				[&scope, &joined](const ca::error* const error) noexcept -> void {
					if (error != nullptr)
						ca::impl::scope_access::abandon(scope);
					else
						joined = scope.join();
				});
			if (!ran)
				return ran.propagate();
			return joined;
		}

	} // namespace impl


	namespace threads {


		// -- SCOPE ----------------------------------------------------------

		/* @DOC body(ca::thread_scope<>&) in a context (ca::with), then a join of every thread it
		   started, whatever ended it: nothing the threads use needs to outlive this call. body
		   returns void or result<void>. Fails with body's error, or the error of a trap in it, else
		   with the first thread's failure. The threads may borrow what lives outside body, not
		   body's own variables: those are gone while the join waits. A failure, of body or of a
		   thread, asks the threads taking a ca::stop_token to stop; one that takes none and waits
		   for something body would have done waits for ever when body failed before. */
		template <typename F>
		requires ca::is_invocable<F&, ca::thread_scope<>&>
		[[nodiscard]] auto scope(F&& body) noexcept -> ca::result<void> {

			ca::thread_scope<> scope{};
			return ca::impl::run_scope(scope, body);
		}

		/* @DOC scope over a ca::thread_scope drawing from source, an allocator or a resource. */
		template <ca::is_allocator_source S, typename F>
		requires ca::is_invocable<F&, ca::thread_scope<ca::allocator_of<S>>&>
		[[nodiscard]] auto scope_in(S&& source, F&& body) noexcept -> ca::result<void> {

			ca::thread_scope<ca::allocator_of<S>> scope{ca::as_allocator(source)};
			return ca::impl::run_scope(scope, body);
		}

	} // namespace threads

} // namespace ca

#endif // ca_resources_thread_scope_hpp
