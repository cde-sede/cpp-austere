#ifndef ca_primitives_atomic_impl_atomic_exchange_hpp
#define ca_primitives_atomic_impl_atomic_exchange_hpp

#include "1-primitives/atomic/impl/is_atomic_value.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/memory/launder.hpp"
#include "1-primitives/utility/addressof.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ATOMIC EXCHANGE ----------------------------------------------------

	namespace impl {

		/* @DOC value written atomically at object; returns what was there. */
		template <ca::memory_order M, typename T>
		requires ca::impl::is_atomic_value<T>
		[[nodiscard, gnu::always_inline]] inline auto atomic_exchange(T* const object, T value) noexcept -> T {
			if constexpr (ca::impl::is_atomic_word<T>)
				return __atomic_exchange_n(object, value, static_cast<int>(M));
			else {
				alignas(T) unsigned char bytes[sizeof(T)];
				__atomic_exchange(object, ca::addressof(value), reinterpret_cast<T*>(bytes), static_cast<int>(M));
				return *ca::launder(reinterpret_cast<T*>(bytes));
			}
		}

	} // namespace impl

} // namespace ca

#endif // ca_primitives_atomic_impl_atomic_exchange_hpp
