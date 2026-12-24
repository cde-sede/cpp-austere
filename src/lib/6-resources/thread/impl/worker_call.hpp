#ifndef ca_resources_thread_impl_worker_call_hpp
#define ca_resources_thread_impl_worker_call_hpp

#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/traits/invoke_result.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/sync/stop_token.hpp"
#include "4-lifecycle/is_cleanable.hpp"
#include "6-resources/thread/impl/is_task.hpp"
#include "6-resources/thread/impl/thread_task.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- WORKER CALL --------------------------------------------------------

	namespace impl {

		/* @DOC F called with the T of a ca::worker, as a job: is_task when F takes a T&, then a
		   ca::stop_token or nothing. */
		template <typename F, typename T>
		struct worker_call final {

				using self = ca::impl::worker_call<F, T>;

				F _function;
				T* _value;

				auto operator()(void) noexcept -> decltype(auto)
				requires ca::is_invocable<F&, T&> {
					return _function(*_value);
				}

				auto operator()(const ca::stop_token stop) noexcept -> decltype(auto)
				requires (!ca::is_invocable<F&, T&>) && ca::is_invocable<F&, T&, ca::stop_token> {
					return _function(*_value, stop);
				}

		}; // struct worker_call

		/* @DOC Whether F can be given to a ca::worker<T>. */
		template <typename F, typename T>
		concept is_worker_call = ca::is_invocable<F&, T&> || ca::is_invocable<F&, T&, ca::stop_token>;

		/* @DOC Makes the T of a ca::worker in the storage at _value from what Build returns. */
		template <typename Build, typename T>
		struct worker_build final {

				using self = ca::impl::worker_build<Build, T>;

				Build _build;
				T* _value;

				[[nodiscard]] auto operator()(void) noexcept -> ca::result<void> {

					if constexpr (ca::impl::thread_value_of<ca::invoke_result<Build&>>::FALLIBLE) {
						auto built = _build();
						if (!built)
							return built.propagate();
						ca::construct_at(_value, *ca::move(built));
					}
					else
						ca::construct_at(_value, _build());
					return {};
				}

		}; // struct worker_build

		/* @DOC Ends the T of a ca::worker: cleanup() when it has one, then its destructor. */
		template <typename T>
		struct worker_end final {

				using self = ca::impl::worker_end<T>;

				T* _value;

				[[nodiscard]] auto operator()(void) noexcept -> ca::result<void> {

					ca::result<void> cleaned{};
					if constexpr (ca::is_cleanable<T>)
						cleaned = _value->cleanup();
					ca::destroy_at(_value);
					return cleaned;
				}

		}; // struct worker_end

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_impl_worker_call_hpp
