#ifndef ca_primitives_atomic_atomic_hpp
#define ca_primitives_atomic_atomic_hpp

#include "1-primitives/atomic/impl/atomic_compare_exchange.hpp"
#include "1-primitives/atomic/impl/atomic_exchange.hpp"
#include "1-primitives/atomic/impl/atomic_load.hpp"
#include "1-primitives/atomic/impl/atomic_store.hpp"
#include "1-primitives/atomic/impl/is_atomic_value.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/traits/is_integral.hpp"
#include "1-primitives/traits/is_same.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ATOMIC -------------------------------------------------------------

	namespace impl {

		consteval auto failure_order(const ca::memory_order order) noexcept -> ca::memory_order {

			if (order == ca::memory_order::acq_rel)
				return ca::memory_order::acquire;
			if (order == ca::memory_order::release)
				return ca::memory_order::relaxed;
			return order;
		}

	} // namespace impl


	/* @DOC Lock-free atomic value: an integer, pointer, enum or float, or a trivially copyable
	   type without padding of 1, 2, 4 or 8 bytes (two u32 as one word), held aligned to its
	   size. Types needing libatomic are rejected, so every operation is async-signal-safe.
	   Orderings are template arguments, seq_cst by default. */
	template <typename T>
	requires ca::impl::is_atomic_value<T>
	class atomic final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::atomic<T>;


			// -- private members --------------------------------------------

			alignas(sizeof(T)) T _value;


		public:

			// -- public lifecycle -------------------------------------------

			constexpr atomic(void) noexcept
			: _value{} {
			}

			constexpr explicit atomic(const T value) noexcept
			: _value{value} {
			}

			atomic(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			template <ca::memory_order M = ca::memory_order::seq_cst>
			[[nodiscard]] auto load(void) const noexcept -> T {
				return ca::impl::atomic_load<M>(&_value);
			}


			// -- modifiers --------------------------------------------------

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto store(const T value) noexcept -> void {
				ca::impl::atomic_store<M>(&_value, value);
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto exchange(const T value) noexcept -> T {
				return ca::impl::atomic_exchange<M>(&_value, value);
			}

			/* @DOC Stores desired if the value equals expected; otherwise expected receives the
			   value. The failure order defaults from the success order. Compares bytes: floats
			   as bits, so -0 differs from +0 and a NaN can match. */
			template <ca::memory_order S = ca::memory_order::seq_cst, ca::memory_order F = ca::impl::failure_order(S)>
			[[nodiscard]] auto compare_exchange_weak(T& expected, const T desired) noexcept -> bool {
				return ca::impl::atomic_compare_exchange<S, F, true>(&_value, expected, desired);
			}

			template <ca::memory_order S = ca::memory_order::seq_cst, ca::memory_order F = ca::impl::failure_order(S)>
			[[nodiscard]] auto compare_exchange_strong(T& expected, const T desired) noexcept -> bool {
				return ca::impl::atomic_compare_exchange<S, F, false>(&_value, expected, desired);
			}

			/* @DOC Fetch operations: integers other than bool; return the previous value. */
			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_add(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_add(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_sub(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_sub(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_and(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_and(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_or(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_or(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_xor(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_xor(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_nand(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_nand(&_value, value, static_cast<int>(M));
			}

			/* @DOC The same operations returning the new value. On x86-64 add and sub are one
			   lock xadd either way; the bitwise ones need a cmpxchg loop when the result is
			   used. */
			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto add_fetch(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_add_fetch(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto sub_fetch(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_sub_fetch(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto and_fetch(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_and_fetch(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto or_fetch(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_or_fetch(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto xor_fetch(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_xor_fetch(&_value, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto nand_fetch(const T value) noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_nand_fetch(&_value, value, static_cast<int>(M));
			}


			// -- assertions -------------------------------------------------

			static_assert(__atomic_always_lock_free(sizeof(T), 0), "ca::atomic requires a lock-free type");

	}; // class atomic

} // namespace ca

#endif // ca_primitives_atomic_atomic_hpp
