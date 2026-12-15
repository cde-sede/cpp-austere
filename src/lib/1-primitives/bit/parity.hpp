#ifndef ca_primitives_bit_parity_hpp
#define ca_primitives_bit_parity_hpp

#include "1-primitives/bit/impl/is_bit_unsigned.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PARITY -------------------------------------------------------------

	/* @DOC True when value has an odd number of 1 bits. Unsigned integers only. The parity flag
	   of a folded xor on x86-64, popcnt not needed. */
	template <typename T>
	requires ca::impl::is_bit_unsigned<T>
	[[nodiscard]] constexpr auto parity(const T value) noexcept -> bool {

		if constexpr (sizeof(T) <= sizeof(unsigned int))
			return __builtin_parity(value) != 0;
		else if constexpr (sizeof(T) <= sizeof(unsigned long))
			return __builtin_parityl(value) != 0;
		else
			return __builtin_parityll(value) != 0;
	}

} // namespace ca

#endif // ca_primitives_bit_parity_hpp
