#ifndef ca_primitives_simd_convert_hpp
#define ca_primitives_simd_convert_hpp

#include "1-primitives/bit/bit_cast.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/simd/lane_of.hpp"
#include "1-primitives/simd/lanes.hpp"


// -- CA SIMD NAMESPACE ------------------------------------------------------

namespace ca::simd {


	// -- CONVERT ------------------------------------------------------------

	/* @DOC Each lane of from converted to the lane type of to, as static_cast converts one value
	   (floats to integers truncate toward zero, undefined out of range). The lane counts are
	   equal; the widths may differ: 4 floats to 4 doubles fill a 32-byte vector. At compile
	   time lane by lane, which clang 18 cannot do on vectors directly. */
	template <typename From, typename To>
	requires (ca::simd::lanes<From> == ca::simd::lanes<To>)
	[[gnu::always_inline]] constexpr auto convert(const From& from, To& to) noexcept -> void {
		if consteval {
			struct sources final {
					ca::simd::lane_of<From> _values[ca::simd::lanes<From>];
			};
			struct targets final {
					ca::simd::lane_of<To> _values[ca::simd::lanes<To>];
			};
			const sources each = ca::bit_cast<sources>(from);
			targets result{};
			for (ca::usz i = 0U; i < ca::simd::lanes<From>; ++i)
				result._values[i] = static_cast<ca::simd::lane_of<To>>(each._values[i]);
			to = __builtin_bit_cast(To, result);
		} else {
			to = __builtin_convertvector(from, To);
		}
	}

} // namespace ca::simd

#endif // ca_primitives_simd_convert_hpp
