#ifndef ca_resources_thread_impl_thread_task_hpp
#define ca_resources_thread_impl_thread_task_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/memory/launder.hpp"
#include "1-primitives/traits/is_void.hpp"
#include "1-primitives/traits/remove_cv.hpp"
#include "1-primitives/utility/forward.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/sync/stop_token.hpp"
#include "3-system/trace/snapshot.hpp"
#include "4-lifecycle/impl/run_context.hpp"
#include "6-resources/thread/impl/is_task.hpp"
#include "6-resources/thread/impl/thread_packet.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- THREAD TASK --------------------------------------------------------

	namespace impl {

		template <typename T>
		struct thread_value_of final {
				using self = ca::impl::thread_value_of<T>;
				using type = ca::remove_cv<T>;
				static constexpr bool FALLIBLE = false;
		}; // struct thread_value_of

		template <typename T>
		struct thread_value_of<ca::result<T, ca::error>> final {
				using self = ca::impl::thread_value_of<ca::result<T, ca::error>>;
				using type = T;
				static constexpr bool FALLIBLE = true;
		}; // struct thread_value_of

		/* @DOC The R of the ca::thread<R> running F: what F returns, or the T of a result<T>. */
		template <typename F>
		using thread_value = typename ca::impl::thread_value_of<ca::impl::task_result<F>>::type;


		/* @DOC The block of a thread running F: its packet (Packet, a thread_packet<R> or what derives
		   from it, built from the block's size and alignment, then args) and F. run, the thread's
		   entry, calls F in the thread's root context, records the outcome, destroys F, then opens
		   the latch; a failure asks the packet's stop source first. refuse records error and does the
		   rest without calling F. */
		template <typename F, typename R, typename Packet = ca::impl::thread_packet<R>>
		struct thread_task final : Packet {

				using self = ca::impl::thread_task<F, R, Packet>;

				alignas(F) ca::byte _storage[sizeof(F)];

				template <typename G, typename... Args>
				explicit thread_task(G&& function, const Args... args) noexcept
				: Packet{sizeof(self), alignof(self), args...} {
					ca::construct_at(reinterpret_cast<F*>(_storage), ca::forward<G>(function));
				}

				[[nodiscard]] auto _function(void) noexcept -> F& {
					return *ca::launder(reinterpret_cast<F*>(_storage));
				}

				static auto run(void* const argument) noexcept -> void {

					self& task = *static_cast<self*>(argument);
					auto enter = [&task](void) noexcept -> ca::result<void> {
						return task._call();
					};
					auto leave = [&task](const ca::error* const error, ca::outcome) noexcept -> void {
						if (error == nullptr)
							return;
						task._outcome = ca::failure{*error};
						task._trace.emplace(ca::trace::snapshot::of(*error));
						task._stop->request_stop();
					};
					ca::impl::takes_every_trap handles{};
					static_cast<void>(ca::impl::run_context<ca::error>(handles, enter, leave));
					task._end();
				}

				auto refuse(const ca::error error) noexcept -> void {

					this->_outcome = ca::failure{error};
					this->_end();
				}

				/* @DOC The owner may free the block as soon as the latch opens. */
				auto _end(void) noexcept -> void {

					ca::destroy_at(&_function());
					this->_ended.count_down();
				}

				[[nodiscard]] auto _call(void) noexcept -> ca::result<void> {

					using returns = ca::impl::task_result<F>;
					const ca::stop_token stop = this->_stop->token();
					if constexpr (ca::is_void<returns>) {
						ca::impl::run_task(_function(), stop);
						this->_outcome.emplace();
					}
					else if constexpr (ca::impl::thread_value_of<returns>::FALLIBLE) {
						auto returned = ca::impl::run_task(_function(), stop);
						if (!returned)
							return returned.propagate();
						this->_outcome = ca::move(returned);
					}
					else
						this->_outcome.emplace(ca::impl::run_task(_function(), stop));
					return {};
				}

		}; // struct thread_task

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_impl_thread_task_hpp
