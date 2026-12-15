#ifndef ca_primitives_floats_impl_signaling_long_double_hpp
#define ca_primitives_floats_impl_signaling_long_double_hpp

#include "1-primitives/bit/endian.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SIGNALING LONG DOUBLE ----------------------------------------------

	namespace impl {

		/* @DOC A signaling NaN of T, long double, from its bits in the target's format (x87,
		   binary128 or binary64). Not __builtin_nansl: clang refuses that builtin where long
		   double is unsupported (-mgeneral-regs-only) even in a branch never taken, and a
		   conversion from double quiets the NaN. */
		template <typename T>
		[[nodiscard]] consteval auto signaling_long_double(void) noexcept -> T {
			if constexpr (__LDBL_MANT_DIG__ == 64) {
				struct x87 final {
						ca::u64 _significand;
						ca::u16 _sign_exponent;
						ca::u16 _pad16;
						ca::u32 _pad32;
				};
				static_assert(sizeof(x87) == sizeof(T), "ca: unexpected x87 long double size");
				return __builtin_bit_cast(T, x87{0xA000000000000000ULL, 0x7FFFU, 0U, 0U});
			} else if constexpr (__LDBL_MANT_DIG__ == 113) {
				struct words final {
						ca::u64 _first;
						ca::u64 _second;
				};
				constexpr ca::u64 high = 0x7FFF400000000000ULL;
				if constexpr (ca::endian::native == ca::endian::little)
					return __builtin_bit_cast(T, words{0U, high});
				else
					return __builtin_bit_cast(T, words{high, 0U});
			} else {
				return __builtin_bit_cast(T, 0x7FF4000000000000ULL);
			}
		}

	} // namespace impl

} // namespace ca

#endif // ca_primitives_floats_impl_signaling_long_double_hpp
