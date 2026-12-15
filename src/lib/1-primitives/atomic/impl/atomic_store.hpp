#ifndef ca_primitives_atomic_impl_atomic_store_hpp
#define ca_primitives_atomic_impl_atomic_store_hpp

#include "1-primitives/atomic/impl/is_atomic_value.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/utility/addressof.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ATOMIC STORE -------------------------------------------------------

	namespace impl {

		/* @DOC value written atomically at object. */
		template <ca::memory_order M, typename T>
		requires ca::impl::is_atomic_value<T>
		[[gnu::always_inline]] inline auto atomic_store(T* const object, T value) noexcept -> void {

			if constexpr (ca::impl::is_atomic_word<T>)
				__atomic_store_n(object, value, static_cast<int>(M));
			else
				__atomic_store(object, ca::addressof(value), static_cast<int>(M));
		}

	} // namespace impl

} // namespace ca

#endif // ca_primitives_atomic_impl_atomic_store_hpp
