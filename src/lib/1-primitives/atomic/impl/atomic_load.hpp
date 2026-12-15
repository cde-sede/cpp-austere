#ifndef ca_primitives_atomic_impl_atomic_load_hpp
#define ca_primitives_atomic_impl_atomic_load_hpp

#include "1-primitives/atomic/impl/is_atomic_value.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/memory/launder.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ATOMIC LOAD --------------------------------------------------------

	namespace impl {

		/* @DOC The value at object, read atomically: __atomic_load_n for integers and pointers,
		   else the generic __atomic_load into bytes that become the T (T need not be
		   default-constructible). Same instruction either way. */
		template <ca::memory_order M, typename T>
		requires ca::impl::is_atomic_value<T>
		[[nodiscard, gnu::always_inline]] inline auto atomic_load(const T* const object) noexcept -> T {
			if constexpr (ca::impl::is_atomic_word<T>)
				return __atomic_load_n(object, static_cast<int>(M));
			else {
				alignas(T) unsigned char bytes[sizeof(T)];
				__atomic_load(object, reinterpret_cast<T*>(bytes), static_cast<int>(M));
				return *ca::launder(reinterpret_cast<T*>(bytes));
			}
		}

	} // namespace impl

} // namespace ca

#endif // ca_primitives_atomic_impl_atomic_load_hpp
