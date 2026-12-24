#ifndef ca_lifecycle_sync_guarded_hpp
#define ca_lifecycle_sync_guarded_hpp

#include "1-primitives/traits/invoke_result.hpp"
#include "1-primitives/traits/is_default_constructible.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/traits/is_reference.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/sync/condition.hpp"
#include "3-system/sync/mutex.hpp"
#include "4-lifecycle/impl/run_releasing.hpp"
#include "4-lifecycle/is_cleanable.hpp"
#include "4-lifecycle/sync/locked.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- GUARDED ------------------------------------------------------------

	/* @DOC A T that is only reached with its mutex held: with(f) locks, calls f(T&) and unlocks,
	   also when f traps (ca::locked). f returns by value, so no reference outlives the lock by
	   accident. After a trap the T stays usable, as f left it: there is no poisoning. Not
	   recursive: with inside with never returns. Constant-initialized when T is; neither copyable
	   nor movable. */
	template <typename T>
	class guarded final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::guarded<T>;


		public:

			// -- public types -----------------------------------------------

			using type = T;


		private:

			// -- private members --------------------------------------------

			ca::mutex _mutex;
			T _value;


		public:

			// -- public lifecycle -------------------------------------------

			constexpr guarded(void) noexcept requires ca::is_default_constructible<T>
			: _mutex{}, _value{} {
			}

			constexpr explicit guarded(T value) noexcept
			: _mutex{}, _value{ca::move(value)} {
			}

			guarded(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			/* @DOC The value without locking, for when no other thread can reach it: before they
			   start, after they are joined. */
			[[nodiscard]] constexpr auto unguarded(void) noexcept -> T& {
				return _value;
			}


			// -- methods ----------------------------------------------------

			/* @DOC f(T&) under the lock; returns what f returns. */
			template <typename F>
			requires ca::is_invocable<F&, T&>
			auto with(F&& f) noexcept -> ca::invoke_result<F&, T&> {

				static_assert(!ca::is_reference<ca::invoke_result<F&, T&>>, "ca::guarded: f returns a reference, which would outlive the lock");
				return ca::locked(_mutex, [this, &f](void) noexcept -> ca::invoke_result<F&, T&> {
					return f(_value);
				});
			}

			/* @DOC f(T&) under the lock once predicate(const T&) holds, sleeping on changed until
			   then, the lock released meanwhile. Whoever makes it hold notifies changed. */
			template <typename P, typename F>
			requires ca::is_invocable<P&, const T&> && ca::is_invocable<F&, T&>
			auto with_when(ca::condition& changed, P&& predicate, F&& f) noexcept -> ca::invoke_result<F&, T&> {

				static_assert(!ca::is_reference<ca::invoke_result<F&, T&>>, "ca::guarded: f returns a reference, which would outlive the lock");
				return ca::locked(_mutex, [this, &changed, &predicate, &f](void) noexcept -> ca::invoke_result<F&, T&> {
					changed.wait(_mutex, [this, &predicate](void) noexcept -> bool {
						return predicate(static_cast<const T&>(_value));
					});
					return f(_value);
				});
			}

			/* @DOC The value's cleanup(), under the lock. */
			[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> requires ca::is_cleanable<T> {
				return this->with([](T& value) noexcept {
					return value.cleanup();
				});
			}

	}; // class guarded

} // namespace ca

#endif // ca_lifecycle_sync_guarded_hpp
