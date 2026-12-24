#ifndef ca_resources_parallel_invoke_hpp
#define ca_resources_parallel_invoke_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/traits/is_void.hpp"
#include "1-primitives/traits/remove_reference.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/tuple.hpp"
#include "6-resources/parallel/impl/invoke_chain.hpp"
#include "6-resources/parallel/impl/place.hpp"
#include "6-resources/parallel/impl/run_chunks.hpp"
#include "6-resources/thread/impl/thread_task.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PARALLEL -----------------------------------------------------------

	namespace impl {

		template <typename... Ts>
		struct invoke_value_of final {
				using self = ca::impl::invoke_value_of<Ts...>;
				static_assert((!ca::is_void<Ts> && ...), "ca::parallel::invoke: the functions all return a value, or all return nothing");
				using type = ca::tuple<Ts...>;
		}; // struct invoke_value_of

		template <typename... Ts>
		requires (ca::is_void<Ts> && ...)
		struct invoke_value_of<Ts...> final {
				using self = ca::impl::invoke_value_of<Ts...>;
				using type = void;
		}; // struct invoke_value_of

		template <typename... Fs>
		using invoke_value = typename ca::impl::invoke_value_of<ca::impl::thread_value<ca::remove_reference<Fs>>...>::type;

	} // namespace impl


	namespace parallel {


		// -- INVOKE ---------------------------------------------------------

		/* @DOC Calls the functions, each once, on the threads of place and the calling one, the first
		   given begun first; returns when all have ended. Functions returning a T or a result<T>
		   give a ca::tuple of the Ts, in the order given; functions all returning void or
		   result<void> give nothing. Failures and traps as in for_range: functions not begun by
		   then are not called, and values returned by the others are cleaned up when cleanable.
		   errc::invalid_argument when place is not live. */
		template <ca::parallel::is_place P, typename... Fs>
		requires (sizeof...(Fs) != 0U) && (ca::is_invocable<Fs&> && ...)
		[[nodiscard]] auto invoke(P& place, Fs&&... functions) noexcept -> ca::result<ca::impl::invoke_value<Fs...>> {

			using value = ca::impl::invoke_value<Fs...>;

			ca::impl::invoke_chain<ca::remove_reference<Fs>...> chain{functions...};
			auto run = [&chain](const ca::usz chunk, ca::usz, ca::usz) noexcept -> ca::result<void> {
				return chain.run(chunk);
			};
			const auto done = ca::impl::run_chunks(ca::impl::place::core(place), sizeof...(Fs), 1U, ca::impl::chunk_body::of(run));
			if constexpr (ca::is_void<value>)
				return done;
			else {
				if (!done) [[unlikely]] {
					chain.drop();
					return done.propagate();
				}
				return chain.template take<value>();
			}
		}

	} // namespace parallel

} // namespace ca

#endif // ca_resources_parallel_invoke_hpp
