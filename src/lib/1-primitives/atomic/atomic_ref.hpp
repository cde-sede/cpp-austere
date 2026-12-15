#ifndef ca_primitives_atomic_atomic_ref_hpp
#define ca_primitives_atomic_atomic_ref_hpp

#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/impl/atomic_compare_exchange.hpp"
#include "1-primitives/atomic/impl/atomic_exchange.hpp"
#include "1-primitives/atomic/impl/atomic_load.hpp"
#include "1-primitives/atomic/impl/atomic_store.hpp"
#include "1-primitives/atomic/impl/is_atomic_value.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/traits/is_integral.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/utility/addressof.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ATOMIC REF ---------------------------------------------------------

	/* @DOC Atomic operations on a value held elsewhere, of the types ca::atomic holds: memory
	   laid out by someone else (an ABI's guard word, a field shared with C, a futex word inside
	   a larger structure). The API of ca::atomic, every operation const. While any atomic_ref to
	   an object is in use, every access to it goes through an atomic_ref. Only types aligned to
	   their size are accepted, so every object of T is aligned enough to be lock-free (a struct
	   of two u32 needs alignas(8)). Copyable: copies view the same object. */
	template <typename T>
	requires ca::impl::is_atomic_value<T>
	class atomic_ref final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::atomic_ref<T>;


		public:

			// -- public types -----------------------------------------------

			using type = T;


		private:

			// -- private members --------------------------------------------

			T* _object;


		public:

			// -- public lifecycle -------------------------------------------

			explicit atomic_ref(T& object) noexcept
			: _object{ca::addressof(object)} {
			}

			atomic_ref(const self&) noexcept = default;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			/* @DOC The object, for what takes its address (a futex word's syscall). */
			[[nodiscard]] auto address(void) const noexcept -> T* {
				return _object;
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			[[nodiscard]] auto load(void) const noexcept -> T {
				return ca::impl::atomic_load<M>(_object);
			}


			// -- modifiers --------------------------------------------------

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto store(const T value) const noexcept -> void {
				ca::impl::atomic_store<M>(_object, value);
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto exchange(const T value) const noexcept -> T {
				return ca::impl::atomic_exchange<M>(_object, value);
			}

			/* @DOC As ca::atomic's: desired stored if the object equals expected, else expected
			   receives it; the failure order defaults from the success order. */
			template <ca::memory_order S = ca::memory_order::seq_cst, ca::memory_order F = ca::impl::failure_order(S)>
			[[nodiscard]] auto compare_exchange_weak(T& expected, const T desired) const noexcept -> bool {
				return ca::impl::atomic_compare_exchange<S, F, true>(_object, expected, desired);
			}

			template <ca::memory_order S = ca::memory_order::seq_cst, ca::memory_order F = ca::impl::failure_order(S)>
			[[nodiscard]] auto compare_exchange_strong(T& expected, const T desired) const noexcept -> bool {
				return ca::impl::atomic_compare_exchange<S, F, false>(_object, expected, desired);
			}

			/* @DOC Fetch operations: integers other than bool; return the previous value. */
			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_add(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_add(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_sub(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_sub(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_and(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_and(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_or(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_or(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_xor(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_xor(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto fetch_nand(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_fetch_nand(_object, value, static_cast<int>(M));
			}

			/* @DOC The same operations returning the new value, as ca::atomic's. */
			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto add_fetch(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_add_fetch(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto sub_fetch(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_sub_fetch(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto and_fetch(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_and_fetch(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto or_fetch(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_or_fetch(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto xor_fetch(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_xor_fetch(_object, value, static_cast<int>(M));
			}

			template <ca::memory_order M = ca::memory_order::seq_cst>
			auto nand_fetch(const T value) const noexcept -> T requires (ca::is_integral<T> && !ca::is_same<T, bool>) {
				return __atomic_nand_fetch(_object, value, static_cast<int>(M));
			}


			// -- assertions -------------------------------------------------

			static_assert(__atomic_always_lock_free(sizeof(T), 0), "ca::atomic_ref requires a lock-free type");
			static_assert(alignof(T) == sizeof(T), "ca::atomic_ref requires a type aligned to its size");

	}; // class atomic_ref

} // namespace ca

#endif // ca_primitives_atomic_atomic_ref_hpp
