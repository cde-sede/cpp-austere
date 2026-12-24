#ifndef ca_resources_io_impl_async_promise_hpp
#define ca_resources_io_impl_async_promise_hpp

#include "1-primitives/coroutine/coroutine_handle.hpp"
#include "1-primitives/coroutine/suspend_always.hpp"
#include "1-primitives/debug/unreachable.hpp"
#include "1-primitives/memory/max_alignment.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "6-resources/io/impl/async_frame.hpp"
#include "6-resources/io/impl/async_state.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		template <typename T>
		class async;


		// -- ASYNC PROMISE --------------------------------------------------

		namespace impl {

			/* @DOC How an async coroutine ends: control passes to its caller without growing the
			   stack. */
			struct async_end final {

					using self = ca::io::impl::async_end;

					[[nodiscard]] constexpr auto await_ready(void) const noexcept -> bool {
						return false;
					}

					template <typename P>
					[[nodiscard]] auto await_suspend(const ca::coroutine_handle<P> coroutine) const noexcept -> ca::coroutine_handle<> {
						return coroutine.promise().finish();
					}

					constexpr auto await_resume(void) const noexcept -> void {
					}

			}; // struct async_end


			/* @DOC The promise of ca::io::async<T>: the chain state, where the frame comes from, and
			   the result once the coroutine ended. */
			template <typename T>
			class async_promise final : public ca::io::impl::async_state, public ca::io::impl::async_frame {


				private:

					// -- friends --------------------------------------------

					friend class ca::io::async<T>;


					// -- private types --------------------------------------

					using self = ca::io::impl::async_promise<T>;


					// -- private members ------------------------------------

					ca::optional<ca::result<T>> _result;


				public:

					// -- public lifecycle -----------------------------------

					async_promise(void) noexcept
					: _result{} {
					}


					// -- methods --------------------------------------------

					[[nodiscard]] auto get_return_object(void) noexcept -> ca::io::async<T> {
						return ca::io::async<T>{ca::coroutine_handle<self>::from_promise(*this)};
					}

					[[nodiscard]] static auto get_return_object_on_allocation_failure(void) noexcept -> ca::io::async<T> {
						return ca::io::async<T>{ca::coroutine_handle<self>{}};
					}

					[[nodiscard]] auto initial_suspend(void) const noexcept -> ca::suspend_always {
						return {};
					}

					[[nodiscard]] auto final_suspend(void) const noexcept -> ca::io::impl::async_end {
						return {};
					}

					auto return_value(ca::result<T> result) noexcept -> void {
						_result.emplace(ca::move(result));
					}

					[[noreturn]] auto unhandled_exception(void) const noexcept -> void {
						ca::unreachable();
					}


				private:

					// -- assertions -----------------------------------------

					static_assert(alignof(ca::result<T>) <= ca::max_alignment, "ca::io::async<T>: coroutine frames are not over-aligned");

			}; // class async_promise

		} // namespace impl

	} // namespace io

} // namespace ca

#endif // ca_resources_io_impl_async_promise_hpp
