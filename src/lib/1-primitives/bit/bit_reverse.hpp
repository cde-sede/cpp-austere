#ifndef ca_primitives_bit_bit_reverse_hpp
#define ca_primitives_bit_bit_reverse_hpp

#include "1-primitives/bit/byteswap.hpp"
#include "1-primitives/bit/impl/is_bit_unsigned.hpp"
#include "1-primitives/config/has_builtin.hpp"
#include "1-primitives/integers/bits.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- BIT REVERSE --------------------------------------------------------

	/* @DOC value with its bits in reverse order: bit 0 swapped with the top bit, and so on.
	   Unsigned integers only. The bitreverse builtins where the compiler has them (clang; rbit
	   on AArch64); else adjacent bits, pairs and nibbles swapped in a 64-bit word, then its
	   bytes. */
	template <typename T>
	requires ca::impl::is_bit_unsigned<T>
	[[nodiscard]] constexpr auto bit_reverse(const T value) noexcept -> T {

#if ca_has_builtin(__builtin_bitreverse64)
		if constexpr (sizeof(T) == 1U)
			return static_cast<T>(__builtin_bitreverse8(static_cast<ca::u8>(value)));
		else if constexpr (sizeof(T) == 2U)
			return static_cast<T>(__builtin_bitreverse16(static_cast<ca::u16>(value)));
		else if constexpr (sizeof(T) == 4U)
			return static_cast<T>(__builtin_bitreverse32(static_cast<ca::u32>(value)));
		else
			return static_cast<T>(__builtin_bitreverse64(static_cast<ca::u64>(value)));
#else
		ca::u64 bits = value;
		bits = ((bits >> 1U) & 0x5555555555555555ULL) | ((bits & 0x5555555555555555ULL) << 1U);
		bits = ((bits >> 2U) & 0x3333333333333333ULL) | ((bits & 0x3333333333333333ULL) << 2U);
		bits = ((bits >> 4U) & 0x0f0f0f0f0f0f0f0fULL) | ((bits & 0x0f0f0f0f0f0f0f0fULL) << 4U);
		return static_cast<T>(ca::byteswap(bits) >> (64U - ca::bits<T>));
#endif
	}

} // namespace ca

#endif // ca_primitives_bit_bit_reverse_hpp
