/* The correctly rounded functions: special operands first (C23 Annex F), then the cases whose
   result is exact or lies a hair from an exact number, then Ziv's strategy over balls.

   1. EXACT AND NEAR-EXACT RESULTS

   Ziv's loop ends once the ball rounds one way, which never happens when the exact value is
   itself a rounding boundary (a representable number in a directed mode, a midpoint to
   nearest). Those cases are caught first:
   - exact: 2^k for exp2, 10^k (k <= 55) for exp10, k for log2 of 2^k and log10 of 10^k, the
     multiples of 1/2 for sinpi, cospi and tanpi (and +-1 at the quarters for tanpi), the
     simple angles of the pi functions, perfect powers for pow, pown, rootn, compoundn and cbrt,
     and every ball that stays exact (hypot, rsqrt of 4^k, integer powers that fit 128 bits);
   - a hair away: f(x) = x (1 + c x^2 + ...) for |x| below 2^-(p/2 + 3), f(x) = 1 + c x for |x|
     below 2^-(p + 3), and the like at the far ends (tanh(x) = 1 - tiny, e^x - 1 = -1 + tiny):
     the result rounds as the exact number moved by the sign of c (ball's nudge).

   2. RANGE

   Operands whose result certainly overflows or underflows (|x| >= 2^15 for exp) round
   2^(+-2^20), which gives infinity or the largest number, zero or the least subnormal, as the
   rounding direction says. */

#include "1-primitives/bit/bit_cast.hpp"
#include "1-primitives/bit/countl_zero.hpp"
#include "1-primitives/bit/countr_zero.hpp"
#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/compiler.hpp"
#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/math/impl/ball.hpp"
#include "1-primitives/math/impl/elementary.hpp"
#include "1-primitives/math/impl/functions.hpp"
#include "1-primitives/math/impl/math_tables.hpp"
#include "1-primitives/math/impl/quick.hpp"
#include "1-primitives/traits/conditional.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/remove_cv.hpp"

#if ca_math_available()

/* Layer 1 calls nothing outside ca: no loop turned into memcpy or memset, no stack protector. */
#if ca_compiler(clang)
#	pragma clang attribute push(__attribute__((no_builtin, no_stack_protector)), apply_to = function)
#else
#	pragma GCC optimize("no-tree-loop-distribute-patterns", "no-stack-protector")
#endif


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- OPERANDS -----------------------------------------------------------

	namespace math::impl {

		/* @DOC A float decoded: (-1)^_negative _m 2^_e when finite, else which special value. */
		struct operand final {
				using self = ca::math::impl::operand;
				ca::u64 _m;
				ca::i64 _e;
				bool _negative;
				bool _zero;
				bool _infinite;
				bool _nan;
		}; // struct operand

		/* @DOC An x87 80-bit long double: the significand, its integer bit explicit, then the sign
		   and the exponent, padded to 16 bytes. */
		struct extended_layout final {
				using self = ca::math::impl::extended_layout;
				ca::u64 _significand;
				ca::u16 _sign_exponent;
				ca::u16 _padding[3];
		}; // struct extended_layout

		/* @DOC Whether a number is an integer, and an odd one. */
		struct parity final {
				using self = ca::math::impl::parity;
				bool _integer;
				bool _odd;
		}; // struct parity

		/* @DOC A number x as |x| = 2k + (_quadrant + r) / 2, k an integer, r = (-1)^_negative_part
		   _part 2^_scale in [-1/2, 1/2]: pi |x| is _quadrant right angles and r of one; _half
		   when r is +-1/2. */
		struct turns final {
				using self = ca::math::impl::turns;
				int _quadrant;
				ca::u64 _part;
				ca::i64 _scale;
				bool _negative_part;
				bool _half;
		}; // struct turns

		/* @DOC An exponent of pow: (-1)^_negative _m 2^_e, nonzero. */
		struct exponent_operand final {
				using self = ca::math::impl::exponent_operand;
				ca::u64 _m;
				ca::i64 _e;
				bool _negative;
		}; // struct exponent_operand

	} // namespace math::impl

} // namespace ca


// -- FORMATS ----------------------------------------------------------------

template <typename T>
static constexpr bool IS_EXTENDED = ca::is_same<T, long double>;

template <typename T>
static constexpr ca::math::impl::format FORMAT = IS_EXTENDED<T> ? ca::math::impl::EXTENDED : (ca::is_same<T, ca::f32> ? ca::math::impl::BINARY32 : ca::math::impl::BINARY64);

template <typename T>
static constexpr int PRECISION = FORMAT<T>._precision;

template <typename T>
static auto decode(const T x) noexcept -> ca::math::impl::operand {

	ca::math::impl::operand o{};
	if constexpr (IS_EXTENDED<T>) {
		const ca::math::impl::extended_layout b = ca::bit_cast<ca::math::impl::extended_layout>(x);
		o._negative = (b._sign_exponent >> 15U) != 0U;
		const int field = b._sign_exponent & 0x7FFF;
		if (field == 0x7FFF) {
			if ((b._significand << 1U) == 0U)
				o._infinite = true;
			else
				o._nan = true;
		} else if (field == 0) {
			if (b._significand == 0U)
				o._zero = true;
			o._m = b._significand;
			o._e = 1 - 16383 - 63;
		} else if ((b._significand >> 63U) == 0U) {
			o._nan = true;
		} else {
			o._m = b._significand;
			o._e = field - 16383 - 63;
		}
	} else {
		using U = ca::conditional<sizeof(T) == 4U, ca::u32, ca::u64>;
		constexpr int MANTISSA = PRECISION<T> - 1;
		constexpr int BIAS = FORMAT<T>._max_exponent;
		constexpr int TOP = 2 * BIAS + 1;
		const U b = ca::bit_cast<U>(x);
		o._negative = (b >> (sizeof(T) * 8U - 1U)) != 0U;
		const int field = static_cast<int>(b >> MANTISSA & static_cast<U>(TOP));
		const ca::u64 fraction = static_cast<ca::u64>(b & ((static_cast<U>(1) << MANTISSA) - 1U));
		if (field == TOP) {
			if (fraction == 0U)
				o._infinite = true;
			else
				o._nan = true;
		} else if (field == 0) {
			if (fraction == 0U)
				o._zero = true;
			o._m = fraction;
			o._e = 1 - BIAS - MANTISSA;
		} else {
			o._m = fraction | ca::u64{1} << MANTISSA;
			o._e = field - BIAS - MANTISSA;
		}
	}
	return o;
}

template <typename T>
static auto encode(const ca::math::impl::rounded& r) noexcept -> T {
	if constexpr (IS_EXTENDED<T>) {
		ca::math::impl::extended_layout b{};
		b._sign_exponent = r._negative ? 0x8000U : 0U;
		if (r._infinite) {
			b._sign_exponent = static_cast<ca::u16>(b._sign_exponent | 0x7FFFU);
			  b._significand = ca::u64{1} << 63U;
		} else if (r._significand != 0U) {
			if ((r._significand >> 63U) != 0U)
				b._sign_exponent = static_cast<ca::u16>(b._sign_exponent | static_cast<ca::u16>(r._exponent + 63 + 16383));
			b._significand = r._significand;
		}
		return ca::bit_cast<long double>(b);
	} else {
		using U = ca::conditional<sizeof(T) == 4U, ca::u32, ca::u64>;
		constexpr int MANTISSA = PRECISION<T> - 1;
		constexpr int BIAS = FORMAT<T>._max_exponent;
		U b = r._negative ? static_cast<U>(static_cast<U>(1) << (sizeof(T) * 8U - 1U)) : static_cast<U>(0U);
		if (r._infinite)
			b |= static_cast<U>(static_cast<U>(2 * BIAS + 1) << MANTISSA);
		else if ((r._significand >> MANTISSA) != 0U)
			b |= static_cast<U>(static_cast<U>(r._exponent + MANTISSA + BIAS) << MANTISSA) | static_cast<U>(r._significand & ((ca::u64{1} << MANTISSA) - 1U));
		else
			b |= static_cast<U>(r._significand);
		return ca::bit_cast<T>(b);
	}
}

template <typename T>
static auto mode(void) noexcept -> ca::math::impl::rounding {

#if ca_architecture(x86_64)
	if constexpr (IS_EXTENDED<T>) {
		ca::u16 control;
		asm volatile("fnstcw %0" : "=m"(control));
		return static_cast<ca::math::impl::rounding>(control >> 10U & 3U);
	} else {
		ca::u32 control;
		asm volatile("stmxcsr %0" : "=m"(control));
		return static_cast<ca::math::impl::rounding>(control >> 13U & 3U);
	}
#else
	return ca::math::impl::rounding::nearest;
#endif
}

template <typename T>
static auto finish(const ca::math::impl::rounded& r, ca::math::impl::status& s) noexcept -> T {

	if (r._overflow)
		s = ca::math::impl::status::range;
	else if (r._inexact && (r._significand >> (PRECISION<T> - 1)) == 0U)
		s = ca::math::impl::status::range;
	return encode<T>(r);
}

template <typename T, typename F>
static auto evaluate(ca::math::impl::status& s, F&& f) noexcept -> T {
	return finish<T>(ca::math::impl::ziv(FORMAT<T>, mode<T>(), f), s);
}


// -- SPECIAL VALUES ---------------------------------------------------------

template <typename T>
static auto quiet(const T x) noexcept -> T {
	return x + x;
}

template <typename T>
static auto infinity(const bool negative) noexcept -> T {

	T value;
	if constexpr (IS_EXTENDED<T>)
		value = __builtin_infl();
	else if constexpr (ca::is_same<T, ca::f32>)
		value = __builtin_inff();
	else
		value = __builtin_inf();
	return negative ? -value : value;
}

template <typename T>
static auto domain(ca::math::impl::status& s) noexcept -> T {

	s = ca::math::impl::status::domain;
	if constexpr (IS_EXTENDED<T>)
		return __builtin_nanl("");
	else if constexpr (ca::is_same<T, ca::f32>)
		return __builtin_nanf("");
	else
		return __builtin_nan("");
}

template <typename T>
static auto pole(const bool negative, ca::math::impl::status& s) noexcept -> T {

	s = ca::math::impl::status::pole;
	return infinity<T>(negative);
}

template <typename T>
static auto signed_zero(const bool negative) noexcept -> T {
	return negative ? -T{0} : T{0};
}

template <typename T>
static auto signed_value(const T value, const bool negative) noexcept -> T {
	return negative ? -value : value;
}


// -- OPERANDS ---------------------------------------------------------------

/* |x| below 2^top, at least 2^(top - 1). */
static auto top(const ca::math::impl::operand& o) noexcept -> ca::i64 {
	return o._e + (64 - ca::countl_zero(o._m));
}

/* The midpoint is negative. */
static auto negative_mid(const ca::math::impl::ball& b) noexcept -> bool {
	return b._mid._negative;
}

static auto negative_mid(const ca::math::impl::quick& b) noexcept -> bool {
	return b._hi < 0.0;
}

template <typename N>
static auto ball_of(const ca::math::impl::operand& o, const N n) noexcept -> ca::math::impl::ball_type<N> {
	return ca::math::impl::exact(o._m, o._e, o._negative, n);
}

template <typename N>
static auto magnitude_of(const ca::math::impl::operand& o, const N n) noexcept -> ca::math::impl::ball_type<N> {
	return ca::math::impl::exact(o._m, o._e, false, n);
}

static auto odd_part(ca::u64& m, ca::i64& e) noexcept -> void {

	const int z = ca::countr_zero(m);
	m >>= z;
	e += z;
}

/* |x| against 1: -1, 0 or 1. */
static auto unit_compare(const ca::math::impl::operand& o) noexcept -> int {

	const ca::i64 t = top(o);
	if (t <= 0)
		return -1;
	if (t >= 2)
		return 1;
	return (o._m & (o._m - 1U)) == 0U ? 0 : 1;
}

static auto classify(const ca::math::impl::operand& o) noexcept -> ca::math::impl::parity {

	if (o._zero)
		return {true, false};
	if (o._infinite || o._nan)
		return {false, false};
	if (o._e >= 0)
		return {true, o._e == 0 && (o._m & 1U) != 0U};
	const ca::i64 shift = -o._e;
	if (shift >= 64)
		return {false, false};
	if ((o._m & ((ca::u64{1} << shift) - 1U)) != 0U)
		return {false, false};
	return {true, (o._m >> shift & 1U) != 0U};
}

/* x as an integer, when it is one below 2^62 in magnitude. */
static auto integer_value(const ca::math::impl::operand& o, ca::i64& value) noexcept -> bool {

	if (o._zero) {
		value = 0;
		return true;
	}
	if (!classify(o)._integer || top(o) > 62)
		return false;
	const ca::u64 magnitude = o._e >= 0 ? o._m << o._e : o._m >> -o._e;
	value = o._negative ? -static_cast<ca::i64>(magnitude) : static_cast<ca::i64>(magnitude);
	return true;
}

template <typename N>
static auto beyond(const bool large, const bool negative, const N n) noexcept -> ca::math::impl::ball_type<N> {
	return ca::math::impl::exact(1U, large ? ca::i64{1} << 20 : -(ca::i64{1} << 20), negative, n);
}

template <typename N>
static auto from_wide(const ca::math::impl::wide value, const ca::i64 exponent, const bool negative, const N n) noexcept -> ca::math::impl::ball_type<N> {

	const ca::u64 limbs[2] = {static_cast<ca::u64>(value), static_cast<ca::u64>(value >> 64U)};
	return ca::math::impl::from_limbs(limbs, 2, exponent, negative, n);
}

/* base^count in 128 bits, false when it does not fit. */
static auto power_wide(const ca::u64 base, ca::u64 count, ca::math::impl::wide& out) noexcept -> bool {

	ca::math::impl::wide result = 1U;
	for (; count > 0U; --count)
		if (__builtin_mul_overflow(result, static_cast<ca::math::impl::wide>(base), &result))
			return false;
	out = result;
	return true;
}

/* The square root of value, when it is a perfect square. */
static auto perfect_sqrt(const ca::u64 value, ca::u64& root) noexcept -> bool {

	ca::u64 rest = value;
	ca::u64 r = 0U;
	for (ca::u64 bit = ca::u64{1} << 62U; bit != 0U; bit >>= 2U) {
		if (rest >= r + bit) {
			rest -= r + bit;
			r = (r >> 1U) + bit;
		} else {
			r >>= 1U;
		}
	}
	root = r;
	return rest == 0U;
}

static auto power_of_five(const ca::u64 k, ca::math::impl::wide& out) noexcept -> bool {
	return power_wide(5U, k, out);
}


// -- EXPONENTIAL ------------------------------------------------------------

enum class base : int {
	e,
	two,
	ten,
};

template <typename N>
static auto scaled(const ca::math::impl::ball_type<N>& x, const base b, const N n) noexcept -> ca::math::impl::ball_type<N> {

	switch (b) {
		case base::two:
			return ca::math::impl::mul(x, ca::math::impl::ln2(n), n);
		case base::ten:
			return ca::math::impl::mul(x, ca::math::impl::ln10(n), n);
		case base::e:
			break;
	}
	return x;
}

template <typename T>
static auto exponential(const T x, const base b, const bool minus_one, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite)
		return o._negative ? (minus_one ? T{-1} : T{0}) : x;
	if (o._zero)
		return minus_one ? x : T{1};
	const ca::i64 t = top(o);
	if (t > 15) {
		if (!o._negative)
			return evaluate<T>(s, [](const auto n) { return beyond(true, false, n); });
		if (minus_one)
			return evaluate<T>(s, [](const auto n) { return ca::math::impl::nudge(ca::math::impl::neg(ca::math::impl::one(n)), true, n); });
		return evaluate<T>(s, [](const auto n) { return beyond(false, false, n); });
	}
	if (t <= -(P + 3)) {
		if (!minus_one)
			return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::one(n), !o._negative, n); });
		if (b == base::e)
			return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(o, n), true, n); });
	}
	ca::i64 k = 0;
	if (b != base::e && integer_value(o, k)) {
		if (b == base::two) {
			if (!minus_one)
				return evaluate<T>(s, [&](const auto n) { return ca::math::impl::exact(1U, k, false, n); });
			if (k > P + 3)
				return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::exact(1U, k, false, n), false, n); });
			if (k < -(P + 3))
				return evaluate<T>(s, [](const auto n) { return ca::math::impl::nudge(ca::math::impl::neg(ca::math::impl::one(n)), true, n); });
			return evaluate<T>(s, [&](const auto n) { return ca::math::impl::sub(ca::math::impl::exact(1U, k, false, n), ca::math::impl::one(n), n); });
		}
		ca::math::impl::wide five = 0U;
		if (k >= 0 && power_of_five(static_cast<ca::u64>(k), five))
			return evaluate<T>(s, [&](const auto n) {
				const auto p = from_wide(five, k, false, n);
				return minus_one ? ca::math::impl::sub(p, ca::math::impl::one(n), n) : p;
			});
	}
	if (minus_one && o._negative && t >= 8)
		return evaluate<T>(s, [](const auto n) { return ca::math::impl::nudge(ca::math::impl::neg(ca::math::impl::one(n)), true, n); });
	return evaluate<T>(s, [&](const auto n) {
		const auto a = scaled(ball_of(o, n), b, n);
		return minus_one ? ca::math::impl::expm1(a, n) : ca::math::impl::exp(a, n);
	});
}

template <typename T>
auto ca::math::impl::exp(const T x, ca::math::impl::status& s) noexcept -> T {
	return exponential(x, base::e, false, s);
}

template <typename T>
auto ca::math::impl::exp2(const T x, ca::math::impl::status& s) noexcept -> T {
	return exponential(x, base::two, false, s);
}

template <typename T>
auto ca::math::impl::exp10(const T x, ca::math::impl::status& s) noexcept -> T {
	return exponential(x, base::ten, false, s);
}

template <typename T>
auto ca::math::impl::expm1(const T x, ca::math::impl::status& s) noexcept -> T {
	return exponential(x, base::e, true, s);
}

template <typename T>
auto ca::math::impl::exp2m1(const T x, ca::math::impl::status& s) noexcept -> T {
	return exponential(x, base::two, true, s);
}

template <typename T>
auto ca::math::impl::exp10m1(const T x, ca::math::impl::status& s) noexcept -> T {
	return exponential(x, base::ten, true, s);
}


// -- LOGARITHM --------------------------------------------------------------

template <typename T>
static auto logarithm(const T x, const base b, const bool plus_one, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (plus_one) {
		if (o._zero)
			return x;
		if (o._negative) {
			const int c = o._infinite ? 1 : unit_compare(o);
			if (c > 0)
				return domain<T>(s);
			if (c == 0)
				return pole<T>(true, s);
		}
		if (o._infinite)
			return x;
	} else {
		if (o._zero)
			return pole<T>(true, s);
		if (o._negative)
			return domain<T>(s);
		if (o._infinite)
			return x;
		if (unit_compare(o) == 0)
			return T{0};
	}
	const auto argument = [&](const auto n) {
		const auto xb = ball_of(o, n);
		return plus_one ? ca::math::impl::add(ca::math::impl::one(n), xb, n) : xb;
	};
	ca::u64 odd = 0U;
	ca::i64 e = 0;
	if (b != base::e && ca::math::impl::exact_value(argument(2), 2, odd, e)) {
		if (b == base::two && odd == 1U)
			return static_cast<T>(e);
		ca::math::impl::wide five = 0U;
		if (b == base::ten && e >= 1 && power_of_five(static_cast<ca::u64>(e), five) && five == odd)
			return static_cast<T>(e);
	}
	if (plus_one && b != base::e && !o._negative && top(o) > P + 3) {
		ca::u64 m = o._m;
		ca::i64 k = o._e;
		odd_part(m, k);
		ca::math::impl::wide five = 0U;
		const bool exact = b == base::two ? m == 1U : (k >= 1 && power_of_five(static_cast<ca::u64>(k), five) && five == m);
		if (exact)
			return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::exact(static_cast<ca::u64>(k), 0, false, n), true, n); });
	}
	if (plus_one && b == base::e && top(o) <= -(P + 3))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(o, n), false, n); });
	return evaluate<T>(s, [&](const auto n) {
		const auto l = plus_one ? ca::math::impl::log1p(ball_of(o, n), n) : ca::math::impl::log(ball_of(o, n), n);
		switch (b) {
			case base::two:
				return ca::math::impl::div(l, ca::math::impl::ln2(n), n);
			case base::ten:
				return ca::math::impl::div(l, ca::math::impl::ln10(n), n);
			case base::e:
				break;
		}
		return l;
	});
}

template <typename T>
auto ca::math::impl::log(const T x, ca::math::impl::status& s) noexcept -> T {
	return logarithm(x, base::e, false, s);
}

template <typename T>
auto ca::math::impl::log2(const T x, ca::math::impl::status& s) noexcept -> T {
	return logarithm(x, base::two, false, s);
}

template <typename T>
auto ca::math::impl::log10(const T x, ca::math::impl::status& s) noexcept -> T {
	return logarithm(x, base::ten, false, s);
}

template <typename T>
auto ca::math::impl::log1p(const T x, ca::math::impl::status& s) noexcept -> T {
	return logarithm(x, base::e, true, s);
}

template <typename T>
auto ca::math::impl::log2p1(const T x, ca::math::impl::status& s) noexcept -> T {
	return logarithm(x, base::two, true, s);
}

template <typename T>
auto ca::math::impl::log10p1(const T x, ca::math::impl::status& s) noexcept -> T {
	return logarithm(x, base::ten, true, s);
}


// -- TRIGONOMETRIC ----------------------------------------------------------

enum class trig : int {
	sin,
	cos,
	tan,
};

template <typename N>
static auto quadrant_value(const trig f, const int q, const ca::math::impl::ball_type<N>& r, const N n) noexcept -> ca::math::impl::ball_type<N> {

	switch (f) {
		case trig::sin:
			switch (q) {
				case 0:
					return ca::math::impl::sin_reduced(r, n);
				case 1:
					return ca::math::impl::cos_reduced(r, n);
				case 2:
					return ca::math::impl::neg(ca::math::impl::sin_reduced(r, n));
				default:
					return ca::math::impl::neg(ca::math::impl::cos_reduced(r, n));
			}
		case trig::cos:
			switch (q) {
				case 0:
					return ca::math::impl::cos_reduced(r, n);
				case 1:
					return ca::math::impl::neg(ca::math::impl::sin_reduced(r, n));
				case 2:
					return ca::math::impl::neg(ca::math::impl::cos_reduced(r, n));
				default:
					return ca::math::impl::sin_reduced(r, n);
			}
		case trig::tan:
			break;
	}
	const auto sine = ca::math::impl::sin_reduced(r, n);
	const auto cosine = ca::math::impl::cos_reduced(r, n);
	if ((q & 1) == 0)
		return ca::math::impl::div(sine, cosine, n);
	return ca::math::impl::neg(ca::math::impl::div(cosine, sine, n));
}

template <typename T>
static auto trigonometric(const T x, const trig f, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite)
		return domain<T>(s);
	if (o._zero)
		return f == trig::cos ? T{1} : x;
	if (top(o) <= -(P / 2 + 3)) {
		if (f == trig::cos)
			return evaluate<T>(s, [](const auto n) { return ca::math::impl::nudge(ca::math::impl::one(n), false, n); });
		const bool up = f == trig::sin ? o._negative : !o._negative;
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(o, n), up, n); });
	}
	return evaluate<T>(s, [&](const auto n) {
		int q = 0;
		const auto r = ca::math::impl::reduce_half_pi(o._m, o._e, o._negative, n, q);
		return quadrant_value(f, q, r, n);
	});
}

template <typename T>
auto ca::math::impl::sin(const T x, ca::math::impl::status& s) noexcept -> T {
	return trigonometric(x, trig::sin, s);
}

template <typename T>
auto ca::math::impl::cos(const T x, ca::math::impl::status& s) noexcept -> T {
	return trigonometric(x, trig::cos, s);
}

template <typename T>
auto ca::math::impl::tan(const T x, ca::math::impl::status& s) noexcept -> T {
	return trigonometric(x, trig::tan, s);
}

/* |x| = 2 k + q / 2 + r / 2, r in [-1/2, 1/2] exact (the remainder of a binary number); x not an
   integer. */
static auto turns_of(const ca::math::impl::operand& o) noexcept -> ca::math::impl::turns {

	const ca::i64 fraction = -(o._e + 1);
	ca::math::impl::turns t{0, o._m, o._e + 1, false, false};
	if (fraction <= 64) {
		const ca::math::impl::wide mask = (static_cast<ca::math::impl::wide>(1U) << fraction) - 1U;
		const ca::math::impl::wide whole = fraction >= 64 ? 0U : static_cast<ca::math::impl::wide>(o._m) >> fraction;
		ca::math::impl::wide rest = static_cast<ca::math::impl::wide>(o._m) & mask;
		t._quadrant = static_cast<int>(whole & 3U);
		const ca::math::impl::wide middle = static_cast<ca::math::impl::wide>(1U) << (fraction - 1);
		t._half = rest == middle;
		if (rest >= middle) {
			     t._quadrant = (t._quadrant + 1) & 3;
			            rest = (static_cast<ca::math::impl::wide>(1U) << fraction) - rest;
			t._negative_part = true;
		}
		 t._part = static_cast<ca::u64>(rest);
		t._scale = -fraction;
	}
	return t;
}

/* The angle pi r / 2 of t. */
template <typename N>
static auto turns_angle(const ca::math::impl::turns& t, const N n) noexcept -> ca::math::impl::ball_type<N> {
	return ca::math::impl::mul(ca::math::impl::exact(t._part, t._scale, t._negative_part, n), ca::math::impl::ldexp(ca::math::impl::pi(n), -1), n);
}

template <typename T>
static auto trigonometric_pi(const T x, const trig f, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite)
		return domain<T>(s);
	if (o._zero)
		return f == trig::cos ? T{1} : x;
	const ca::math::impl::parity p = classify(o);
	if (p._integer) {
		if (f == trig::sin)
			return signed_zero<T>(o._negative);
		if (f == trig::cos)
			return p._odd ? T{-1} : T{1};
		return signed_zero<T>(o._negative != p._odd);
	}
	if (f == trig::cos && top(o) <= -(P / 2 + 5))
		return evaluate<T>(s, [](const auto n) { return ca::math::impl::nudge(ca::math::impl::one(n), false, n); });
	const ca::math::impl::turns t = turns_of(o);
	const int q = t._quadrant;
	const bool odd_function = f != trig::cos;
	const bool negative = odd_function && o._negative;
	if (t._part == 0U) {
		if (f == trig::sin)
			return signed_value(q == 1 ? T{1} : T{-1}, o._negative);
		if (f == trig::cos)
			return T{0};
		return pole<T>(o._negative != (q != 1), s);
	}
	if (f == trig::tan && t._half)
		return signed_value((q & 1) == 0 ? T{-1} : T{1}, o._negative);
	return evaluate<T>(s, [&](const auto n) {
		const auto v = quadrant_value(f, q, turns_angle(t, n), n);
		return negative ? ca::math::impl::neg(v) : v;
	});
}

template <typename T>
auto ca::math::impl::sinpi(const T x, ca::math::impl::status& s) noexcept -> T {
	return trigonometric_pi(x, trig::sin, s);
}

template <typename T>
auto ca::math::impl::cospi(const T x, ca::math::impl::status& s) noexcept -> T {
	return trigonometric_pi(x, trig::cos, s);
}

template <typename T>
auto ca::math::impl::tanpi(const T x, ca::math::impl::status& s) noexcept -> T {
	return trigonometric_pi(x, trig::tan, s);
}


// -- INVERSE TRIGONOMETRIC --------------------------------------------------

template <typename N>
static auto half_pi(const bool negative, const N n) noexcept -> ca::math::impl::ball_type<N> {

	const auto h = ca::math::impl::ldexp(ca::math::impl::pi(n), -1);
	return negative ? ca::math::impl::neg(h) : h;
}

template <typename N>
static auto in_turns(const ca::math::impl::ball_type<N>& angle, const bool turns, const N n) noexcept -> ca::math::impl::ball_type<N> {
	return turns ? ca::math::impl::div(angle, ca::math::impl::pi(n), n) : angle;
}

template <typename N>
static auto asin_ball(const ca::math::impl::operand& o, const N n) noexcept -> ca::math::impl::ball_type<N> {

	const auto x = ball_of(o, n);
	const auto one = ca::math::impl::one(n);
	const auto d = ca::math::impl::sqrt(ca::math::impl::mul(ca::math::impl::sub(one, x, n), ca::math::impl::add(one, x, n), n), n);
	return ca::math::impl::atan(ca::math::impl::div(x, d, n), n);
}

template <typename N>
static auto acos_ball(const ca::math::impl::operand& o, const N n) noexcept -> ca::math::impl::ball_type<N> {

	const auto x = ball_of(o, n);
	const auto one = ca::math::impl::one(n);
	const auto q = ca::math::impl::div(ca::math::impl::sub(one, x, n), ca::math::impl::add(one, x, n), n);
	return ca::math::impl::ldexp(ca::math::impl::atan(ca::math::impl::sqrt(q, n), n), 1);
}

template <typename T>
static auto arcsine(const T x, const bool turns, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._zero)
		return x;
	const int c = o._infinite ? 1 : unit_compare(o);
	if (c > 0)
		return domain<T>(s);
	if (c == 0) {
		if (turns)
			return signed_value(T{0.5}, o._negative);
		return evaluate<T>(s, [&](const auto n) { return half_pi(o._negative, n); });
	}
	if (!turns && top(o) <= -(P / 2 + 3))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(o, n), !o._negative, n); });
	return evaluate<T>(s, [&](const auto n) { return in_turns(asin_ball(o, n), turns, n); });
}

template <typename T>
static auto arccosine(const T x, const bool turns, ca::math::impl::status& s) noexcept -> T {

	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (turns && o._zero)
		return T{0.5};
	const int c = o._infinite ? 1 : (o._zero ? -1 : unit_compare(o));
	if (c > 0)
		return domain<T>(s);
	if (c == 0) {
		if (!o._negative)
			return T{0};
		if (turns)
			return T{1};
		return evaluate<T>(s, [](const auto n) { return ca::math::impl::pi(n); });
	}
	if (o._zero)
		return evaluate<T>(s, [](const auto n) { return half_pi(false, n); });
	if (turns && top(o) <= -(PRECISION<T> + 3))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::exact(1U, -1, false, n), o._negative, n); });
	return evaluate<T>(s, [&](const auto n) { return in_turns(acos_ball(o, n), turns, n); });
}

template <typename T>
static auto arctangent(const T x, const bool turns, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._zero)
		return x;
	if (o._infinite) {
		if (turns)
			return signed_value(T{0.5}, o._negative);
		return evaluate<T>(s, [&](const auto n) { return half_pi(o._negative, n); });
	}
	if (turns && unit_compare(o) == 0)
		return signed_value(T{0.25}, o._negative);
	if (turns && top(o) > P + 3)
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::exact(1U, -1, o._negative, n), o._negative, n); });
	if (!turns && top(o) <= -(P / 2 + 3))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(o, n), o._negative, n); });
	return evaluate<T>(s, [&](const auto n) { return in_turns(ca::math::impl::atan(ball_of(o, n), n), turns, n); });
}

/* y and x of equal magnitude. */
static auto same_magnitude(const ca::math::impl::operand& y, const ca::math::impl::operand& x) noexcept -> bool {

	ca::u64 my = y._m;
	ca::i64 ey = y._e;
	ca::u64 mx = x._m;
	ca::i64 ex = x._e;
	odd_part(my, ey);
	odd_part(mx, ex);
	return my == mx && ey == ex;
}

template <typename T>
static auto arctangent2(const T y, const T x, const bool turns, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand oy = decode(y);
	const ca::math::impl::operand ox = decode(x);
	if (oy._nan || ox._nan)
		return y + x;
	const bool ny = oy._negative;
	const auto angle = [&](const int numerator, const int quarters) -> T {
		if (turns)
			return signed_value(static_cast<T>(numerator) / static_cast<T>(quarters), ny);
		return evaluate<T>(s, [&](const auto n) {
			const auto a = ca::math::impl::div_integer(ca::math::impl::mul_integer(ca::math::impl::pi(n), static_cast<ca::u64>(numerator), n), static_cast<ca::u64>(quarters), n);
			return ny ? ca::math::impl::neg(a) : a;
		});
	};
	if (oy._zero) {
		if (ox._negative)
			return angle(1, 1);
		return signed_zero<T>(ny);
	}
	if (ox._zero)
		return angle(1, 2);
	if (oy._infinite) {
		if (ox._infinite)
			return ox._negative ? angle(3, 4) : angle(1, 4);
		return angle(1, 2);
	}
	if (ox._infinite) {
		if (ox._negative)
			return angle(1, 1);
		return signed_zero<T>(ny);
	}
	if (turns && same_magnitude(oy, ox))
		return ox._negative ? angle(3, 4) : angle(1, 4);
	if (turns && top(oy) - top(ox) > P + 4)
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::exact(1U, -1, ny, n), ox._negative != ny, n); });
	if (turns && ox._negative && top(oy) - top(ox) < -(P + 4))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::exact(1U, 0, ny, n), ny, n); });
	if (!turns && !ox._negative && top(oy) - top(ox) <= -(P / 2 + 5)) {
		ca::u64 odd = 0U;
		ca::i64 e = 0;
		if (ca::math::impl::exact_value(ca::math::impl::div(ball_of(oy, 2), ball_of(ox, 2), 2), 2, odd, e))
			return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::div(ball_of(oy, n), ball_of(ox, n), n), ny, n); });
	}
	return evaluate<T>(s, [&](const auto n) { return in_turns(ca::math::impl::atan2(ball_of(oy, n), ball_of(ox, n), n), turns, n); });
}

template <typename T>
auto ca::math::impl::asin(const T x, ca::math::impl::status& s) noexcept -> T {
	return arcsine(x, false, s);
}

template <typename T>
auto ca::math::impl::acos(const T x, ca::math::impl::status& s) noexcept -> T {
	return arccosine(x, false, s);
}

template <typename T>
auto ca::math::impl::atan(const T x, ca::math::impl::status& s) noexcept -> T {
	return arctangent(x, false, s);
}

template <typename T>
auto ca::math::impl::atan2(const T y, const T x, ca::math::impl::status& s) noexcept -> T {
	return arctangent2(y, x, false, s);
}

template <typename T>
auto ca::math::impl::asinpi(const T x, ca::math::impl::status& s) noexcept -> T {
	return arcsine(x, true, s);
}

template <typename T>
auto ca::math::impl::acospi(const T x, ca::math::impl::status& s) noexcept -> T {
	return arccosine(x, true, s);
}

template <typename T>
auto ca::math::impl::atanpi(const T x, ca::math::impl::status& s) noexcept -> T {
	return arctangent(x, true, s);
}

template <typename T>
auto ca::math::impl::atan2pi(const T y, const T x, ca::math::impl::status& s) noexcept -> T {
	return arctangent2(y, x, true, s);
}


// -- HYPERBOLIC -------------------------------------------------------------

template <typename T>
auto ca::math::impl::sinh(const T x, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite || o._zero)
		return x;
	if (top(o) > 15)
		return evaluate<T>(s, [&](const auto n) { return beyond(true, o._negative, n); });
	if (top(o) <= -(P / 2 + 3))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(o, n), !o._negative, n); });
	return evaluate<T>(s, [&](const auto n) {
		const auto a = magnitude_of(o, n);
		const auto one = ca::math::impl::one(n);
		ca::math::impl::ball_type<ca::remove_cv<decltype(n)>> v;
		if (top(o) <= 0) {
			const auto u = ca::math::impl::expm1(a, n);
			v = ca::math::impl::div(ca::math::impl::mul(u, ca::math::impl::add(u, ca::math::impl::integer(2U, n), n), n), ca::math::impl::mul_integer(ca::math::impl::add(u, one, n), 2U, n), n);
		} else {
			v = ca::math::impl::ldexp(ca::math::impl::sub(ca::math::impl::exp(a, n), ca::math::impl::exp(ca::math::impl::neg(a), n), n), -1);
		}
		return o._negative ? ca::math::impl::neg(v) : v;
	});
}

template <typename T>
auto ca::math::impl::cosh(const T x, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite)
		return infinity<T>(false);
	if (o._zero)
		return T{1};
	if (top(o) > 15)
		return evaluate<T>(s, [](const auto n) { return beyond(true, false, n); });
	if (top(o) <= -(P / 2 + 3))
		return evaluate<T>(s, [](const auto n) { return ca::math::impl::nudge(ca::math::impl::one(n), true, n); });
	return evaluate<T>(s, [&](const auto n) {
		const auto a = magnitude_of(o, n);
		return ca::math::impl::ldexp(ca::math::impl::add(ca::math::impl::exp(a, n), ca::math::impl::exp(ca::math::impl::neg(a), n), n), -1);
	});
}

template <typename T>
auto ca::math::impl::tanh(const T x, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite)
		return signed_value(T{1}, o._negative);
	if (o._zero)
		return x;
	if (top(o) >= 7)
		return evaluate<T>(s, [&](const auto n) {
			const auto one = ca::math::impl::one(n);
			return ca::math::impl::nudge(o._negative ? ca::math::impl::neg(one) : one, o._negative, n);
		});
	if (top(o) <= -(P / 2 + 3))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(o, n), o._negative, n); });
	return evaluate<T>(s, [&](const auto n) {
		const auto u = ca::math::impl::expm1(ca::math::impl::ldexp(magnitude_of(o, n), 1), n);
		const auto v = ca::math::impl::div(u, ca::math::impl::add(u, ca::math::impl::integer(2U, n), n), n);
		return o._negative ? ca::math::impl::neg(v) : v;
	});
}

template <typename T>
auto ca::math::impl::asinh(const T x, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite || o._zero)
		return x;
	if (top(o) <= -(P / 2 + 3))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(o, n), o._negative, n); });
	return evaluate<T>(s, [&](const auto n) {
		const auto a = magnitude_of(o, n);
		const auto one = ca::math::impl::one(n);
		const auto root = ca::math::impl::sqrt(ca::math::impl::add(ca::math::impl::mul(a, a, n), one, n), n);
		ca::math::impl::ball_type<ca::remove_cv<decltype(n)>> v;
		if (top(o) <= 0)
			v = ca::math::impl::log1p(ca::math::impl::add(a, ca::math::impl::div(ca::math::impl::mul(a, a, n), ca::math::impl::add(one, root, n), n), n), n);
		else
			v = ca::math::impl::log(ca::math::impl::add(a, root, n), n);
		return o._negative ? ca::math::impl::neg(v) : v;
	});
}

template <typename T>
auto ca::math::impl::acosh(const T x, ca::math::impl::status& s) noexcept -> T {

	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._negative || o._zero)
		return domain<T>(s);
	if (o._infinite)
		return x;
	const int c = unit_compare(o);
	if (c < 0)
		return domain<T>(s);
	if (c == 0)
		return T{0};
	return evaluate<T>(s, [&](const auto n) {
		const auto a = ball_of(o, n);
		const auto one = ca::math::impl::one(n);
		if (top(o) <= 1) {
			const auto t = ca::math::impl::sub(a, one, n);
			const auto root = ca::math::impl::sqrt(ca::math::impl::mul(t, ca::math::impl::add(t, ca::math::impl::integer(2U, n), n), n), n);
			return ca::math::impl::log1p(ca::math::impl::add(t, root, n), n);
		}
		const auto root = ca::math::impl::sqrt(ca::math::impl::sub(ca::math::impl::mul(a, a, n), one, n), n);
		return ca::math::impl::log(ca::math::impl::add(a, root, n), n);
	});
}

template <typename T>
auto ca::math::impl::atanh(const T x, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._zero)
		return x;
	const int c = o._infinite ? 1 : unit_compare(o);
	if (c > 0)
		return domain<T>(s);
	if (c == 0)
		return pole<T>(o._negative, s);
	if (top(o) <= -(P / 2 + 3))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(o, n), !o._negative, n); });
	return evaluate<T>(s, [&](const auto n) {
		const auto a = magnitude_of(o, n);
		const auto q = ca::math::impl::div(ca::math::impl::ldexp(a, 1), ca::math::impl::sub(ca::math::impl::one(n), a, n), n);
		const auto v = ca::math::impl::ldexp(ca::math::impl::log1p(q, n), -1);
		return o._negative ? ca::math::impl::neg(v) : v;
	});
}


// -- ROOTS ------------------------------------------------------------------

/* The odd r with r^count == m, m odd, when there is one: a binary search below 2^(64 / count). */
static auto integer_root(const ca::u64 m, const ca::u64 count, ca::u64& r) noexcept -> bool {

	if (m == 1U) {
		r = 1U;
		return true;
	}
	if (count >= 64U)
		return false;
	ca::u64 low = 1U;
	ca::u64 high = ca::u64{1} << ((64U + count - 1U) / count);
	while (low <= high) {
		const ca::u64 middle = low + (high - low) / 2U;
		ca::u64 value = 1U;
		bool above = false;
		for (ca::u64 i = 0U; i < count && !above; ++i)
			above = __builtin_mul_overflow(value, middle, &value) || value > m;
		if (!above && value == m) {
			r = middle;
			return true;
		}
		if (above)
			high = middle - 1U;
		else
			low = middle + 1U;
	}
	return false;
}

/* a^(1 / count), negated when negative, when it is exact: a = m 2^e with m odd, a perfect power,
   and e a multiple of count. */
template <typename T>
static auto exact_root(const ca::math::impl::operand& a, const bool negative, const ca::u64 count, T& out) noexcept -> bool {

	ca::u64 m = a._m;
	ca::i64 e = a._e;
	odd_part(m, e);
	const ca::i64 c = static_cast<ca::i64>(count);
	ca::u64 r = 0U;
	if (count > ca::u64{1} << 62U || e % c != 0 || !integer_root(m, count, r))
		return false;
	ca::math::impl::rounded candidate = ca::math::impl::round_midpoint(ca::math::impl::exact(r, e / c, negative, 2), 2, FORMAT<T>, ca::math::impl::rounding::nearest);
	candidate._inexact = false;
	               out = encode<T>(candidate);
	return true;
}

template <typename T>
auto ca::math::impl::cbrt(const T x, ca::math::impl::status& s) noexcept -> T {

	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite || o._zero)
		return x;
	const auto root = [&](const auto n) {
		const auto v = ca::math::impl::exp(ca::math::impl::div_integer(ca::math::impl::log(magnitude_of(o, n), n), 3U, n), n);
		return o._negative ? ca::math::impl::neg(v) : v;
	};
	ca::math::impl::operand a = o;
	a._negative = false;
	T out{};
	if (exact_root<T>(a, o._negative, 3U, out))
		return out;
	return evaluate<T>(s, root);
}

template <typename T>
auto ca::math::impl::hypot(const T x, const T y, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	ca::math::impl::operand a = decode(x);
	ca::math::impl::operand b = decode(y);
	if (a._infinite || b._infinite)
		return infinity<T>(false);
	if (a._nan || b._nan)
		return x + y;
	if (a._zero && b._zero)
		return T{0};
	a._negative = false;
	b._negative = false;
	if (a._zero || (!b._zero && top(b) > top(a))) {
		const ca::math::impl::operand t = a;
		a = b;
		b = t;
	}
	if (b._zero)
		return evaluate<T>(s, [&](const auto n) { return ball_of(a, n); });
	if (top(a) - top(b) > P + 3)
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ball_of(a, n), true, n); });
	return evaluate<T>(s, [&](const auto n) {
		const auto xa = ball_of(a, n);
		const auto xb = ball_of(b, n);
		return ca::math::impl::sqrt(ca::math::impl::add(ca::math::impl::mul(xa, xa, n), ca::math::impl::mul(xb, xb, n), n), n);
	});
}

template <typename T>
auto ca::math::impl::rsqrt(const T x, ca::math::impl::status& s) noexcept -> T {

	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._zero)
		return pole<T>(o._negative, s);
	if (o._negative)
		return domain<T>(s);
	if (o._infinite)
		return T{0};
	return evaluate<T>(s, [&](const auto n) { return ca::math::impl::div(ca::math::impl::one(n), ca::math::impl::sqrt(ball_of(o, n), n), n); });
}


// -- POWERS -----------------------------------------------------------------

/* e^l, negated when negative, l a ball: a certain overflow or underflow rounds 2^(+-2^20), a
   tiny l rounds 1 moved by its sign. */
template <typename N>
static auto exp_of(const ca::math::impl::ball_type<N>& l, const bool negative, const int precision, const N n) noexcept -> ca::math::impl::ball_type<N> {

	if (!l._valid)
		return l;
	ca::math::impl::ball_type<N> v;
	const bool below = negative_mid(l);
	if (ca::math::impl::is_signed(l, n) && ca::math::impl::exponent(l) >= 16)
		v = beyond(!below, false, n);
	else if (ca::math::impl::is_signed(l, n) && ca::math::impl::magnitude(l, n) < -(precision + 4))
		v = ca::math::impl::nudge(ca::math::impl::one(n), !below, n);
	else
		v = ca::math::impl::exp(l, n);
	return negative ? ca::math::impl::neg(v) : v;
}

/* a^y, a positive finite, y finite nonzero; negated when negative. */
template <typename T>
static auto power(const ca::math::impl::operand& a, const bool negative, const ca::math::impl::exponent_operand y, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	ca::u64 ma = a._m;
	ca::i64 ea = a._e;
	odd_part(ma, ea);
	ca::u64 my = y._m;
	ca::i64 ey = y._e;
	odd_part(my, ey);
	const ca::math::impl::signed_wide sy =y._negative ? -static_cast<ca::math::impl::signed_wide>(my) : static_cast<ca::math::impl::signed_wide>(my);
	if (ma == 1U) {
		bool exact = false;
		ca::math::impl::signed_wide k = 0;
		if (ey >= 0) {
			exact = true;
			    k = ey > 40 ? (ea == 0 ? 0 : ca::i64{1} << 40) * (sy < 0 ? -1 : 1) * (ea < 0 ? -1 : 1) : static_cast<ca::math::impl::signed_wide>(ea) * sy * (static_cast<ca::math::impl::signed_wide>(1) << ey);
		} else if (-ey < 62 && ea % (ca::i64{1} << -ey) == 0) {
			exact = true;
			    k = static_cast<ca::math::impl::signed_wide>(ea / (ca::i64{1} << -ey)) * sy;
		}
		if (exact) {
			const ca::math::impl::signed_wide limit = static_cast<ca::math::impl::signed_wide>(1) << 20;
			if (k > limit)
				k = limit;
			if (k < -limit)
				k = -limit;
			const ca::i64 power2 = static_cast<ca::i64>(k);
			return evaluate<T>(s, [&](const auto n) { return ca::math::impl::exact(1U, power2, negative, n); });
		}
	} else if (!y._negative && ey >= 0 && ey < 7 && my < (ca::u64{1} << 57U)) {
		const ca::u64 count = my << ey;
		ca::math::impl::wide value = 0U;
		if (count * static_cast<ca::u64>(64 - ca::countl_zero(ma)) <= 128U && power_wide(ma, count, value)) {
			const ca::i64 exponent = ea * static_cast<ca::i64>(count);
			return evaluate<T>(s, [&](const auto n) { return from_wide(value, exponent, negative, n); });
		}
	} else if (!y._negative && ey < 0 && ey >= -5) {
		const ca::i64 denominator = ca::i64{1} << -ey;
		ca::u64 root = ma;
		bool perfect = ea % denominator == 0;
		for (ca::i64 i = 0; perfect && i < -ey; ++i)
			perfect = perfect_sqrt(root, root);
		ca::math::impl::wide value = 0U;
		if (perfect && my * static_cast<ca::u64>(64 - ca::countl_zero(root)) <= 128U && power_wide(root, my, value)) {
			const ca::i64 exponent = ea / denominator * static_cast<ca::i64>(my);
			return evaluate<T>(s, [&](const auto n) { return from_wide(value, exponent, negative, n); });
		}
	}
	return evaluate<T>(s, [&](const auto n) {
		const auto l = ca::math::impl::mul(ca::math::impl::exact(y._m, y._e, y._negative, n), ca::math::impl::log(ball_of(a, n), n), n);
		return exp_of(l, negative, P, n);
	});
}

template <typename T>
auto ca::math::impl::pow(const T x, const T y, ca::math::impl::status& s) noexcept -> T {

	const ca::math::impl::operand ox = decode(x);
	const ca::math::impl::operand oy = decode(y);
	if (oy._zero)
		return T{1};
	if (!ox._nan && !ox._negative && !ox._zero && !ox._infinite && unit_compare(ox) == 0)
		return T{1};
	if (ox._nan || oy._nan)
		return x + y;
	const ca::math::impl::parity py = classify(oy);
	const bool odd = py._integer && py._odd;
	if (ox._zero) {
		if (oy._negative)
			return pole<T>(odd && ox._negative, s);
		return signed_zero<T>(odd && ox._negative);
	}
	if (oy._infinite) {
		const int c = ox._infinite ? 1 : unit_compare(ox);
		if (c == 0)
			return T{1};
		return (c > 0) != oy._negative ? infinity<T>(false) : T{0};
	}
	if (ox._infinite) {
		if (!ox._negative)
			return oy._negative ? T{0} : x;
		return oy._negative ? signed_zero<T>(odd) : infinity<T>(odd);
	}
	if (ox._negative && !py._integer)
		return domain<T>(s);
	ca::math::impl::operand a = ox;
	a._negative = false;
	return power<T>(a, ox._negative && odd, {oy._m, oy._e, oy._negative}, s);
}

template <typename T>
auto ca::math::impl::powr(const T x, const T y, ca::math::impl::status& s) noexcept -> T {

	const ca::math::impl::operand ox = decode(x);
	const ca::math::impl::operand oy = decode(y);
	if (ox._nan || oy._nan)
		return x + y;
	if (ox._zero) {
		if (oy._zero)
			return domain<T>(s);
		return oy._negative ? pole<T>(false, s) : T{0};
	}
	if (ox._negative)
		return domain<T>(s);
	if (ox._infinite) {
		if (oy._zero)
			return domain<T>(s);
		return oy._negative ? T{0} : x;
	}
	const int c = unit_compare(ox);
	if (c == 0)
		return oy._infinite ? domain<T>(s) : T{1};
	if (oy._zero)
		return T{1};
	if (oy._infinite)
		return (c > 0) != oy._negative ? infinity<T>(false) : T{0};
	return power<T>(ox, false, {oy._m, oy._e, oy._negative}, s);
}

static auto magnitude_of_count(const long long n) noexcept -> ca::u64 {
	return n < 0 ? ca::u64{0} - static_cast<ca::u64>(n) : static_cast<ca::u64>(n);
}

template <typename T>
auto ca::math::impl::pown(const T x, const long long n, ca::math::impl::status& s) noexcept -> T {

	const ca::math::impl::operand o = decode(x);
	if (n == 0)
		return T{1};
	if (o._nan)
		return quiet(x);
	const bool odd = (n & 1) != 0;
	const bool negative = o._negative && odd;
	if (o._zero)
		return n < 0 ? pole<T>(negative, s) : signed_zero<T>(negative);
	if (o._infinite)
		return n > 0 ? infinity<T>(negative) : signed_zero<T>(negative);
	ca::math::impl::operand a = o;
	a._negative = false;
	return power<T>(a, negative, {magnitude_of_count(n), 0, n < 0}, s);
}

template <typename T>
auto ca::math::impl::rootn(const T x, const long long n, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (n == 0)
		return domain<T>(s);
	if (o._nan)
		return quiet(x);
	const bool odd = (n & 1) != 0;
	if (o._negative && !o._zero && !odd)
		return domain<T>(s);
	if (o._zero)
		return n < 0 ? pole<T>(odd && o._negative, s) : signed_zero<T>(odd && o._negative);
	if (o._infinite)
		return n > 0 ? x : signed_zero<T>(o._negative);
	if (n == 1)
		return x;
	const ca::u64 count = magnitude_of_count(n);
	ca::math::impl::operand a = o;
	a._negative = false;
	ca::u64 ma = a._m;
	ca::i64 ea = a._e;
	odd_part(ma, ea);
	if (n < 0) {
		if (ma == 1U && static_cast<ca::u64>(ea < 0 ? -ea : ea) % count == 0U) {
			const ca::i64 k = -(ea / static_cast<ca::i64>(count));
			return evaluate<T>(s, [&](const auto w) { return ca::math::impl::exact(1U, k, o._negative, w); });
		}
	}
	const auto root = [&](const auto w) {
		auto l = ca::math::impl::log(ball_of(a, w), w);
		l = ca::math::impl::div_integer(l, count, w);
		if (n < 0)
			l = ca::math::impl::neg(l);
		return exp_of(l, o._negative, P, w);
	};
	T out{};
	if (n > 0 && exact_root<T>(a, o._negative, count, out))
		return out;
	return evaluate<T>(s, root);
}

template <typename T>
auto ca::math::impl::compoundn(const T x, const long long n, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return n == 0 ? T{1} : quiet(x);
	if (o._negative && !o._zero) {
		const int c = o._infinite ? 1 : unit_compare(o);
		if (c > 0)
			return domain<T>(s);
		if (n == 0)
			return T{1};
		if (c == 0)
			return n < 0 ? pole<T>(false, s) : T{0};
	}
	if (n == 0 || o._zero)
		return T{1};
	if (o._infinite)
		return n > 0 ? x : T{0};
	if (!o._negative && top(o) > P + 3 + (64 - ca::countl_zero(magnitude_of_count(n)))) {
		ca::u64 m = o._m;
		ca::i64 e = o._e;
		odd_part(m, e);
		const ca::u64 count = magnitude_of_count(n);
		if (m == 1U) {
			const ca::math::impl::signed_wide limit = static_cast<ca::math::impl::signed_wide>(1) << 20;
			ca::math::impl::signed_wide k =static_cast<ca::math::impl::signed_wide>(e) * n;
			k = k > limit ? limit : (k < -limit ? -limit : k);
			const ca::i64 power2 = static_cast<ca::i64>(k);
			return evaluate<T>(s, [&](const auto w) { return ca::math::impl::nudge(ca::math::impl::exact(1U, power2, false, w), n > 0, w); });
		}
		ca::math::impl::wide value = 0U;
		if (n > 0 && count * static_cast<ca::u64>(64 - ca::countl_zero(m)) <= 128U && power_wide(m, count, value) && value >> (P + 1) == 0U) {
			const ca::i64 exponent = e * static_cast<ca::i64>(count);
			return evaluate<T>(s, [&](const auto w) { return ca::math::impl::nudge(from_wide(value, exponent, false, w), true, w); });
		}
	}
	ca::u64 odd = 0U;
	ca::i64 e = 0;
	if (ca::math::impl::exact_value(ca::math::impl::add(ca::math::impl::one(ca::math::impl::MAX_LIMBS), ball_of(o, ca::math::impl::MAX_LIMBS), ca::math::impl::MAX_LIMBS), ca::math::impl::MAX_LIMBS, odd, e)) {
		const ca::math::impl::operand t{odd, e, false, false, false, false};
		return power<T>(t, false, {magnitude_of_count(n), 0, n < 0}, s);
	}
	if (top(o) + (64 - ca::countl_zero(magnitude_of_count(n))) < -(P + 4))
		return evaluate<T>(s, [&](const auto w) { return ca::math::impl::nudge(ca::math::impl::one(w), (n > 0) != o._negative, w); });
	if (n >= -64 && n <= 64)
		return evaluate<T>(s, [&](const auto w) {
			const auto t = ca::math::impl::add(ca::math::impl::one(w), ball_of(o, w), w);
			auto result = ca::math::impl::one(w);
			auto square = t;
			for (ca::u64 k = magnitude_of_count(n); k != 0U; k >>= 1U) {
				if ((k & 1U) != 0U)
					result = ca::math::impl::mul(result, square, w);
				if (k > 1U)
					square = ca::math::impl::mul(square, square, w);
			}
			return n < 0 ? ca::math::impl::div(ca::math::impl::one(w), result, w) : result;
		});
	return evaluate<T>(s, [&](const auto w) {
		const auto l = ca::math::impl::mul_signed(ca::math::impl::log1p(ball_of(o, w), w), n, w);
		return exp_of(l, false, P, w);
	});
}


// -- SERIES -----------------------------------------------------------------

static constexpr ca::u64 SERIES_LIMIT = 1000000U;

/* The bits a ball of precision n carries. */
static auto precision_bits(const int n) noexcept -> ca::i64 {
	return ca::i64{64} * n;
}

static auto precision_bits(ca::math::impl::fast) noexcept -> ca::i64 {
	return 100;
}

/* n with extra limbs, within MAX_LIMBS; the quick precision has no other. */
static auto raised(const int n, const int extra) noexcept -> int {
	return n + extra < ca::math::impl::MAX_LIMBS ? n + extra : ca::math::impl::MAX_LIMBS;
}

static auto raised(const ca::math::impl::fast n, int) noexcept -> ca::math::impl::fast {
	return n;
}

/* term is far below sum: a series stops there. */
template <typename B, typename N>
static auto negligible(const B& term, const B& sum, const N n) noexcept -> bool {
	return ca::math::impl::is_zero(term, n) || ca::math::impl::magnitude(term, n) < ca::math::impl::magnitude(sum, n) - precision_bits(n) - 4;
}


// -- ERROR FUNCTION ---------------------------------------------------------

/* erf x, x positive: 2 / sqrt(pi) e^(-x^2) sum x^(2k + 1) 2^k / (2k + 1)!!, every term positive.
   Once the ratio of two terms, 2 x^2 / (2k + 3), is at most 1/2, the rest is below the last
   term. */
template <typename N>
static auto erf_series(const ca::math::impl::ball_type<N>& x, const N n) noexcept -> ca::math::impl::ball_type<N> {

	const auto x2 = ca::math::impl::mul(x, x, n);
	const auto twice = ca::math::impl::ldexp(x2, 1);
	const ca::i64 grow = ca::math::impl::magnitude(twice, n);
	auto term = x;
	auto sum = x;
	for (ca::u64 k = 1U; k < SERIES_LIMIT; ++k) {
		term = ca::math::impl::div_integer(ca::math::impl::mul(term, twice, n), 2U * k + 1U, n);
		 sum = ca::math::impl::add(sum, term, n);
		const bool shrinking = grow < 1 || (grow < 40 && (ca::u64{1} << (grow + 1)) <= 2U * k + 3U);
		if (!sum._valid || (shrinking && negligible(term, sum, n)))
			break;
	}
	const auto bounded = ca::math::impl::widen(sum, ca::math::impl::magnitude(term, n));
	return ca::math::impl::mul(ca::math::impl::mul(ca::math::impl::two_over_sqrt_pi(n), ca::math::impl::exp(ca::math::impl::neg(x2), n), n), bounded, n);
}

/* erfc x, x at least 4: e^(-x^2) / sqrt(pi) f, f = 1 / (x + (1/2) / (x + (2/2) / (x + ...))). Every
   numerator and denominator is positive: consecutive convergents enclose f, and the ball of the
   last two holds it. */
template <typename N>
static auto erfc_fraction(const ca::math::impl::ball_type<N>& x, const N n) noexcept -> ca::math::impl::ball_type<N> {

	auto a_prev = ca::math::impl::one(n);
	auto a_cur = ca::math::impl::integer(0U, n);
	auto b_prev = a_cur;
	auto b_cur = a_prev;
	auto previous = a_cur;
	auto current = a_cur;
	auto gap = a_cur;
	for (ca::u64 k = 1U; k < SERIES_LIMIT; ++k) {
		auto a_next = ca::math::impl::mul(x, a_cur, n);
		auto b_next = ca::math::impl::mul(x, b_cur, n);
		if (k == 1U) {
			a_next = ca::math::impl::add(a_next, a_prev, n);
			b_next = ca::math::impl::add(b_next, b_prev, n);
		} else {
			a_next = ca::math::impl::add(a_next, ca::math::impl::ldexp(ca::math::impl::mul_integer(a_prev, k - 1U, n), -1), n);
			b_next = ca::math::impl::add(b_next, ca::math::impl::ldexp(ca::math::impl::mul_integer(b_prev, k - 1U, n), -1), n);
		}
		a_prev = a_cur;
		 a_cur = a_next;
		b_prev = b_cur;
		 b_cur = b_next;
		const ca::i64 e = ca::math::impl::exponent(b_cur);
		if (e > 256 || e < -256) {
			a_prev = ca::math::impl::ldexp(a_prev, -e);
			 a_cur = ca::math::impl::ldexp(a_cur, -e);
			b_prev = ca::math::impl::ldexp(b_prev, -e);
			 b_cur = ca::math::impl::ldexp(b_cur, -e);
		}
		if (k % 8U != 0U)
			continue;
		 current = ca::math::impl::div(a_cur, b_cur, n);
		previous = ca::math::impl::div(a_prev, b_prev, n);
		if (!current._valid || !previous._valid)
			return current._valid ? previous : current;
		gap = ca::math::impl::sub(current, previous, n);
		if (ca::math::impl::magnitude(gap, n) < ca::math::impl::magnitude(current, n) - precision_bits(n) + 12)
			break;
	}
	const auto middle = ca::math::impl::widen(ca::math::impl::ldexp(ca::math::impl::add(current, previous, n), -1), ca::math::impl::magnitude(gap, n) - 1);
	const auto scale = ca::math::impl::mul(ca::math::impl::ldexp(ca::math::impl::two_over_sqrt_pi(n), -1), ca::math::impl::exp(ca::math::impl::neg(ca::math::impl::mul(x, x, n)), n), n);
	return ca::math::impl::mul(scale, middle, n);
}

template <typename T>
auto ca::math::impl::erf(const T x, ca::math::impl::status& s) noexcept -> T {

	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite)
		return signed_value(T{1}, o._negative);
	if (o._zero)
		return x;
	const T a = o._negative ? -x : x;
	if (a >= T{8})
		return evaluate<T>(s, [&](const auto n) {
			const auto one = ca::math::impl::one(n);
			return ca::math::impl::nudge(o._negative ? ca::math::impl::neg(one) : one, o._negative, n);
		});
	return evaluate<T>(s, [&](const auto n) {
		const auto m = magnitude_of(o, n);
		const auto v = a < T{4} ? erf_series(m, n) : ca::math::impl::sub(ca::math::impl::one(n), erfc_fraction(m, n), n);
		return o._negative ? ca::math::impl::neg(v) : v;
	});
}

template <typename T>
auto ca::math::impl::erfc(const T x, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite)
		return o._negative ? T{2} : T{0};
	if (o._zero)
		return T{1};
	if (x <= T{-8})
		return evaluate<T>(s, [](const auto n) { return ca::math::impl::nudge(ca::math::impl::integer(2U, n), false, n); });
	if (top(o) <= -(P + 3))
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::one(n), o._negative, n); });
	if (x >= T{128})
		return evaluate<T>(s, [](const auto n) { return beyond(false, false, n); });
	const T a = o._negative ? -x : x;
	const int extra = static_cast<int>((1.4427 * static_cast<double>(a) * static_cast<double>(a) + 16.0) / 64.0) + 1;
	return evaluate<T>(s, [&](const auto n) {
		const auto m = magnitude_of(o, n);
		if (o._negative)
			return a < T{4} ? ca::math::impl::add(ca::math::impl::one(n), erf_series(m, n), n) : ca::math::impl::sub(ca::math::impl::integer(2U, n), erfc_fraction(m, n), n);
		if (a >= T{4})
			return erfc_fraction(m, n);
		const auto w = raised(n, extra);
		return ca::math::impl::narrow(ca::math::impl::sub(ca::math::impl::one(w), erf_series(magnitude_of(o, w), w), w), w, n);
	});
}


// -- GAMMA ------------------------------------------------------------------

/* The least argument of Stirling's series at precision n: there its first STIRLING_COUNT terms
   fall below 2^-(bits + 8) of the result (the least term is about e^(-2 pi z), and past 128
   terms z must grow). */
template <typename N>
static auto stirling_least(const N n) noexcept -> ca::u64 {

	const ca::i64 b = precision_bits(n);
	if (b <= 128)
		return 16U;
	if (b <= 256)
		return 32U;
	if (b <= 512)
		return 64U;
	return b <= 1024 ? 256U : 4096U;
}

/* ln gamma z, z at least stirling_least: (z - 1/2) ln z - z + ln sqrt(2 pi) + sum B_2k /
   (2k (2k - 1) z^(2k - 1)). For z positive the remainder is below the first term left out. */
template <typename N>
static auto log_gamma_large(const ca::math::impl::ball_type<N>& z, const N n) noexcept -> ca::math::impl::ball_type<N> {

	const auto half = ca::math::impl::exact(1U, -1, false, n);
	const auto main = ca::math::impl::add(ca::math::impl::sub(ca::math::impl::mul(ca::math::impl::sub(z, half, n), ca::math::impl::log(z, n), n), z, n), ca::math::impl::ln_sqrt_2pi(n), n);
	const auto inverse = ca::math::impl::div(ca::math::impl::one(n), z, n);
	const auto w = ca::math::impl::mul(inverse, inverse, n);
	auto power = inverse;
	auto sum = ca::math::impl::integer(0U, n);
	for (int k = 1; k <= ca::math::impl::STIRLING_COUNT; ++k) {
		const auto term = ca::math::impl::mul(ca::math::impl::stirling(k, n), power, n);
		if (!term._valid)
			return term;
		if (k == ca::math::impl::STIRLING_COUNT || negligible(term, main, n)) {
			sum = ca::math::impl::widen(sum, ca::math::impl::magnitude(term, n));
			break;
		}
		  sum = ca::math::impl::add(sum, term, n);
		power = ca::math::impl::mul(power, w, n);
	}
	return ca::math::impl::add(main, sum, n);
}

/* How far y (about value) moves up to reach the series. */
template <typename N>
static auto stirling_shift(const double value, const N n) noexcept -> ca::u64 {

	const double least = static_cast<double>(stirling_least(n));
	return value < least ? static_cast<ca::u64>(least - (value > 0.0 ? value : 0.0)) + 1U : 0U;
}

/* y (y + 1) ... (y + count - 1). */
template <typename N>
static auto rising(const ca::math::impl::ball_type<N>& y, const ca::u64 count, const N n) noexcept -> ca::math::impl::ball_type<N> {

	auto p = ca::math::impl::one(n);
	for (ca::u64 j = 0U; j < count; ++j)
		p = ca::math::impl::mul(p, ca::math::impl::add(y, ca::math::impl::integer(j, n), n), n);
	return p;
}

/* ln gamma y, y positive about value: ln gamma(y + c) - ln(y (y + 1) ... (y + c - 1)). */
template <typename N>
static auto log_gamma_positive(const ca::math::impl::ball_type<N>& y, const double value, const N n) noexcept -> ca::math::impl::ball_type<N> {

	const ca::u64 count = stirling_shift(value, n);
	const auto large = log_gamma_large(ca::math::impl::add(y, ca::math::impl::integer(count, n), n), n);
	if (count == 0U)
		return large;
	return ca::math::impl::sub(large, ca::math::impl::log(rising(y, count, n), n), n);
}

/* gamma y, y positive about value: gamma(y + c) / (y (y + 1) ... (y + c - 1)). */
template <typename N>
static auto gamma_positive(const ca::math::impl::ball_type<N>& y, const double value, const N n) noexcept -> ca::math::impl::ball_type<N> {

	const ca::u64 count = stirling_shift(value, n);
	const auto large = ca::math::impl::exp(log_gamma_large(ca::math::impl::add(y, ca::math::impl::integer(count, n), n), n), n);
	if (count == 0U)
		return large;
	return ca::math::impl::div(large, rising(y, count, n), n);
}

/* gamma x < 0 for x negative and not an integer: the integer part of |x| is even. */
static auto gamma_negative(const ca::math::impl::operand& o) noexcept -> bool {

	if (o._e <= -64)
		return true;
	return ((o._m >> -o._e) & 1U) == 0U;
}

template <typename T>
auto ca::math::impl::tgamma(const T x, ca::math::impl::status& s) noexcept -> T {

	constexpr int P = PRECISION<T>;
	const ca::math::impl::operand o = decode(x);
	if (o._nan)
		return quiet(x);
	if (o._infinite)
		return o._negative ? domain<T>(s) : x;
	if (o._zero)
		return pole<T>(o._negative, s);
	const ca::math::impl::parity p = classify(o);
	if (o._negative && p._integer)
		return domain<T>(s);
	const T a = o._negative ? -x : x;
	if (a >= T{2000})
		return evaluate<T>(s, [&](const auto n) { return o._negative ? beyond(false, gamma_negative(o), n) : beyond(true, false, n); });
	ca::i64 whole = 0;
	if (!o._negative && integer_value(o, whole) && whole <= 40)
		return evaluate<T>(s, [&](const auto n) {
			auto f = ca::math::impl::one(n);
			for (ca::i64 j = 2; j < whole; ++j)
				f = ca::math::impl::mul_integer(f, static_cast<ca::u64>(j), n);
			return f;
		});
	if (top(o) <= -(P + 3) && (o._m & (o._m - 1U)) == 0U) {
		const ca::i64 e = -(o._e + (63 - ca::countl_zero(o._m)));
		return evaluate<T>(s, [&](const auto n) { return ca::math::impl::nudge(ca::math::impl::exact(1U, e, o._negative, n), false, n); });
	}
	if (!o._negative)
		return evaluate<T>(s, [&](const auto n) { return gamma_positive(ball_of(o, n), static_cast<double>(x), n); });
	const ca::math::impl::turns t = turns_of(o);
	return evaluate<T>(s, [&](const auto n) {
		const auto y = ca::math::impl::sub(ca::math::impl::one(n), ball_of(o, n), n);
		const auto sine = quadrant_value(trig::sin, t._quadrant, turns_angle(t, n), n);
		const auto g = gamma_positive(y, 1.0 - static_cast<double>(x), n);
		return ca::math::impl::neg(ca::math::impl::div(ca::math::impl::pi(n), ca::math::impl::mul(sine, g, n), n));
	});
}

template <typename T>
auto ca::math::impl::lgamma(const T x, int& sign, ca::math::impl::status& s) noexcept -> T {

	const ca::math::impl::operand o = decode(x);
	sign = 1;
	if (o._nan)
		return quiet(x);
	if (o._infinite)
		return infinity<T>(false);
	if (o._zero) {
		sign = o._negative ? -1 : 1;
		return pole<T>(false, s);
	}
	const ca::math::impl::parity p = classify(o);
	if (o._negative && p._integer)
		return pole<T>(false, s);
	if (x == T{1} || x == T{2})
		return T{0};
	if (!o._negative)
		return evaluate<T>(s, [&](const auto n) { return log_gamma_positive(ball_of(o, n), static_cast<double>(x), n); });
	sign = gamma_negative(o) ? -1 : 1;
	const ca::math::impl::turns t = turns_of(o);
	return evaluate<T>(s, [&](const auto n) {
		const auto y = ca::math::impl::sub(ca::math::impl::one(n), ball_of(o, n), n);
		const auto sine = ca::math::impl::abs(quadrant_value(trig::sin, t._quadrant, turns_angle(t, n), n));
		const auto reflected = ca::math::impl::sub(ca::math::impl::log(ca::math::impl::pi(n), n), ca::math::impl::log(sine, n), n);
		return ca::math::impl::sub(reflected, log_gamma_positive(y, 1.0 - static_cast<double>(x), n), n);
	});
}

template <typename T>
auto ca::math::impl::lgamma(const T x, ca::math::impl::status& s) noexcept -> T {

	int sign = 1;
	return ca::math::impl::lgamma(x, sign, s);
}


// -- INSTANTIATIONS ---------------------------------------------------------

template auto ca::math::impl::exp(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::exp(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::exp(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::exp2(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::exp2(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::exp2(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::exp10(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::exp10(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::exp10(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::expm1(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::expm1(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::expm1(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::exp2m1(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::exp2m1(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::exp2m1(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::exp10m1(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::exp10m1(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::exp10m1(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::log(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::log(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::log(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::log2(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::log2(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::log2(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::log10(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::log10(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::log10(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::log1p(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::log1p(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::log1p(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::log2p1(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::log2p1(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::log2p1(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::log10p1(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::log10p1(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::log10p1(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::sin(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::sin(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::sin(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::cos(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::cos(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::cos(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::tan(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::tan(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::tan(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::sinpi(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::sinpi(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::sinpi(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::cospi(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::cospi(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::cospi(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::tanpi(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::tanpi(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::tanpi(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::asin(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::asin(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::asin(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::acos(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::acos(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::acos(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::atan(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::atan(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::atan(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::atan2(ca::f32, ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::atan2(ca::f64, ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::atan2(long double, long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::asinpi(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::asinpi(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::asinpi(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::acospi(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::acospi(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::acospi(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::atanpi(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::atanpi(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::atanpi(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::atan2pi(ca::f32, ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::atan2pi(ca::f64, ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::atan2pi(long double, long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::sinh(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::sinh(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::sinh(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::cosh(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::cosh(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::cosh(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::tanh(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::tanh(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::tanh(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::asinh(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::asinh(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::asinh(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::acosh(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::acosh(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::acosh(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::atanh(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::atanh(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::atanh(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::cbrt(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::cbrt(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::cbrt(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::hypot(ca::f32, ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::hypot(ca::f64, ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::hypot(long double, long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::rsqrt(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::rsqrt(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::rsqrt(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::pow(ca::f32, ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::pow(ca::f64, ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::pow(long double, long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::powr(ca::f32, ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::powr(ca::f64, ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::powr(long double, long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::pown(ca::f32, long long, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::pown(ca::f64, long long, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::pown(long double, long long, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::rootn(ca::f32, long long, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::rootn(ca::f64, long long, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::rootn(long double, long long, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::compoundn(ca::f32, long long, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::compoundn(ca::f64, long long, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::compoundn(long double, long long, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::erf(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::erf(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::erf(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::erfc(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::erfc(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::erfc(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::tgamma(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::tgamma(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::tgamma(long double, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::lgamma(ca::f32, int&, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::lgamma(ca::f64, int&, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::lgamma(long double, int&, ca::math::impl::status&) noexcept -> long double;
template auto ca::math::impl::lgamma(ca::f32, ca::math::impl::status&) noexcept -> ca::f32;
template auto ca::math::impl::lgamma(ca::f64, ca::math::impl::status&) noexcept -> ca::f64;
template auto ca::math::impl::lgamma(long double, ca::math::impl::status&) noexcept -> long double;

#if ca_compiler(clang)
#	pragma clang attribute pop
#endif

#endif
