// expect: exit 0
// link: both
// ca::simd::convert: integers to floats, floats to integers (truncated), narrowing and widening
// lanes, 16 to 32 bytes; at compile time lane by lane, at run time the builtin.
#include "ca/bit.hpp"
#include "ca/integers.hpp"
#include "ca/simd.hpp"

using ints4    = ca::simd::vec<ca::i32, 4U>;
using floats4  = ca::simd::vec<float, 4U>;
using doubles4 = ca::simd::vec<double, 4U>;
using bytes8   = ca::simd::vec<ca::u8, 8U>;
using shorts8  = ca::simd::vec<ca::i16, 8U>;

[[nodiscard]] constexpr auto check(const ints4 ints, const shorts8 shorts) noexcept -> int {

	floats4 floats{};
	ca::simd::convert(ints, floats);
	ints4 back{};
	ca::simd::convert(floats * 1.5F, back);
	doubles4 wide{};
	ca::simd::convert(floats, wide);
	bytes8 narrow{};
	ca::simd::convert(shorts, narrow);
	struct f4 final {
			float _v[4];
	};
	struct i4 final {
			ca::i32 _v[4];
	};
	struct d4 final {
			double _v[4];
	};
	struct b8 final {
			ca::u8 _v[8];
	};
	const f4 f = ca::bit_cast<f4>(floats);
	const i4 i = ca::bit_cast<i4>(back);
	const d4 d = ca::bit_cast<d4>(wide);
	const b8 b = ca::bit_cast<b8>(narrow);
	if (f._v[0] != -3.0F || f._v[1] != 0.0F || f._v[2] != 7.0F || f._v[3] != 1000000.0F)
		return 1;
	if (i._v[0] != -4 || i._v[1] != 0 || i._v[2] != 10 || i._v[3] != 1500000)
		return 2;
	if (d._v[0] != -3.0 || d._v[3] != 1000000.0)
		return 3;
	if (b._v[0] != 1U || b._v[1] != 255U || b._v[2] != 0x34U || b._v[7] != 8U)
		return 4;
	return 0;
}

static_assert(check(ints4{-3, 0, 7, 1000000}, shorts8{1, -1, 0x1234, 4, 5, 6, 7, 8}) == 0);

static volatile ca::i32 noise = 0;

auto main(void) -> int {
	const ca::i32 n = noise;
	return check(ints4{-3 + n, n, 7, 1000000}, shorts8{static_cast<ca::i16>(1 + n), -1, 0x1234, 4, 5, 6, 7, 8});
}
