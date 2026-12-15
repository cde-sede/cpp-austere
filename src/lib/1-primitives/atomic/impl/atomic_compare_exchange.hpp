#ifndef ca_primitives_atomic_impl_atomic_compare_exchange_hpp
#define ca_primitives_atomic_impl_atomic_compare_exchange_hpp

#include "1-primitives/atomic/impl/is_atomic_value.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/utility/addressof.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ATOMIC COMPARE EXCHANGE --------------------------------------------

	namespace impl {

		/* @DOC desired written at object if its bytes equal expected's; else expected receives
		   them. Weak may fail spuriously. */
		template <ca::memory_order S, ca::memory_order F, bool WEAK, typename T>
		requires ca::impl::is_atomic_value<T>
		[[nodiscard, gnu::always_inline]] inline auto atomic_compare_exchange(T* const object, T& expected, T desired) noexcept -> bool {

			if constexpr (ca::impl::is_atomic_word<T>)
				return __atomic_compare_exchange_n(object, ca::addressof(expected), desired, WEAK, static_cast<int>(S), static_cast<int>(F));
			else
				return __atomic_compare_exchange(object, ca::addressof(expected), ca::addressof(desired), WEAK, static_cast<int>(S), static_cast<int>(F));
		}

	} // namespace impl

} // namespace ca

#endif // ca_primitives_atomic_impl_atomic_compare_exchange_hpp
