#ifndef ca_primitives_bit_redundant_sign_bits_hpp
#define ca_primitives_bit_redundant_sign_bits_hpp

#include "1-primitives/bit/countl_zero.hpp"
#include "1-primitives/bit/impl/is_bit_signed.hpp"
#include "1-primitives/integers/bits.hpp"
#include "1-primitives/traits/make_unsigned.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- REDUNDANT SIGN BITS ------------------------------------------------

	/* @DOC Bits after the sign bit that equal it: how far value shifts left before its sign
	   changes. bits<T> - 1 for 0 and -1. Signed integers only. GCC's clrsb, written as clang
	   expands it, the leading zeros of value xor its sign, minus one: gcc leaves the builtin to
	   libgcc's __clrsbdi2, which programs linked without libc do not have. */
	template <typename T>
	requires ca::impl::is_bit_signed<T>
	[[nodiscard]] constexpr auto redundant_sign_bits(const T value) noexcept -> int {

		using word = ca::make_unsigned<T>;
		const T sign = static_cast<T>(value >> (ca::bits<T> - 1U));
		return ca::countl_zero(static_cast<word>(value ^ sign)) - 1;
	}

} // namespace ca

#endif // ca_primitives_bit_redundant_sign_bits_hpp
