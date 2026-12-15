#ifndef ca_primitives_memory_assume_aligned_hpp
#define ca_primitives_memory_assume_aligned_hpp

#include "1-primitives/bit/has_single_bit.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/is_function.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ASSUME ALIGNED -----------------------------------------------------

	/* @DOC p, which the optimizer may then take as aligned to N bytes, a power of two; undefined
	   when it is not. Loads and stores through the result may use aligned vector instructions.
	   At compile time p itself (gcc does not evaluate the builtin there). */
	template <ca::usz N, typename T>
	requires (ca::has_single_bit(N) && !ca::is_function<T>)
	[[nodiscard, gnu::always_inline]] constexpr auto assume_aligned(T* const p) noexcept -> T* {
		if consteval {
			return p;
		} else {
			return static_cast<T*>(__builtin_assume_aligned(p, N));
		}
	}

} // namespace ca

#endif // ca_primitives_memory_assume_aligned_hpp
