#ifndef ca_resources_parallel_impl_invoke_chain_hpp
#define ca_resources_parallel_impl_invoke_chain_hpp

#include "1-primitives/debug/trap.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/invoke_result.hpp"
#include "1-primitives/traits/is_reference.hpp"
#include "1-primitives/traits/is_void.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/impl/unit.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "4-lifecycle/is_cleanable.hpp"
#include "6-resources/thread/impl/thread_task.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- INVOKE CHAIN -------------------------------------------------------

	namespace impl {

		template <typename T>
		struct stored_value final {
				using self = ca::impl::stored_value<T>;
				using type = T;
		}; // struct stored_value

		template <>
		struct stored_value<void> final {
				using self = ca::impl::stored_value<void>;
				using type = ca::impl::unit;
		}; // struct stored_value

		/* @DOC The functions of ca::parallel::invoke and room for what each returns. */
		template <typename... Fs>
		struct invoke_chain;

		template <>
		struct invoke_chain<> final {

				using self = ca::impl::invoke_chain<>;

				[[nodiscard]] auto run(ca::usz) noexcept -> ca::result<void> {
					return {};
				}

				auto drop(void) noexcept -> void {
				}

				template <typename Tuple, typename... Done>
				[[nodiscard]] auto take(Done&... done) noexcept -> Tuple {
					return Tuple{ca::move(done)...};
				}

		}; // struct invoke_chain

		template <typename F, typename... Rest>
		struct invoke_chain<F, Rest...> final {

				using self    = ca::impl::invoke_chain<F, Rest...>;
				using returns = ca::invoke_result<F&>;
				using value   = ca::impl::thread_value<F>;

				static_assert(!ca::is_reference<returns>, "ca::parallel::invoke: a function returns a reference; return a value or a pointer");

				F* _function;
				ca::optional<typename ca::impl::stored_value<value>::type> _value;
				ca::impl::invoke_chain<Rest...> _rest;

				explicit invoke_chain(F& function, Rest&... rest) noexcept
				: _function{&function}, _value{}, _rest{rest...} {
				}

				/* @DOC Calls function number at, counted from this one. */
				[[nodiscard]] auto run(const ca::usz at) noexcept -> ca::result<void> {

					if (at != 0U)
						return _rest.run(at - 1U);
					if constexpr (ca::impl::thread_value_of<returns>::FALLIBLE) {
						auto returned = (*_function)();
						if (!returned)
							return returned.propagate();
						if constexpr (!ca::is_void<value>)
							_value.emplace(*ca::move(returned));
					}
					else if constexpr (ca::is_void<value>)
						(*_function)();
					else
						_value.emplace((*_function)());
					return {};
				}

				/* @DOC Cleans up what was returned, when another function failed. */
				auto drop(void) noexcept -> void {

					if constexpr (ca::is_cleanable<typename ca::impl::stored_value<value>::type>) {
						if (_value)
							static_cast<void>(_value->cleanup());
					}
					_rest.drop();
				}

				/* @DOC The values as a Tuple, done those before this one's; every function has
				   returned. */
				template <typename Tuple, typename... Done>
				[[nodiscard]] auto take(Done&... done) noexcept -> Tuple {

					if (!_value) [[unlikely]]
						ca::trap("ca::parallel::invoke: a value is missing");
					return _rest.template take<Tuple>(done..., *_value);
				}

		}; // struct invoke_chain

	} // namespace impl

} // namespace ca

#endif // ca_resources_parallel_impl_invoke_chain_hpp
