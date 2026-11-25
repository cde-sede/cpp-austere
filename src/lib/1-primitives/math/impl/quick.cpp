/* The fast tier's kernels on quick balls, each a table and a short series, the remainder of the
   series bounded from the largest value of its argument and added to the radius:

   exp     x = k ln 2 / 64 + r, |r| <= ln 2 / 128: e^x = 2^(k / 64) (1 + p(r)), p the Taylor
           series of e^r - 1 to degree 11 (remainder below |r|^12 2^-28); e^x - 1 kept relative
           near zero as (t - 1) + t p, t = 2^(k / 64) for k / 64 in [-1, 0]
   log     x = 2^e m, m in [1 / sqrt 2, sqrt 2), j = round(64 (m - 1)), t = m c_j - 1 (c_j = 1 at
           j = 0): ln x = e ln 2 - ln c_j + 2 atanh(t / (2 + t)), the series to z^15
   atan    1 / x above 1; j = round(64 x): atan(j / 64) + atan(d), d = (x - j / 64) / (1 + x j / 64),
           the series to d^17
   sin cos |r| = j / 64 + d: sin and cos of j / 64 from the table, of d by their series to d^13
   reduce  below 2^20 (else the multiprecision balls): k = round(2x / pi), x - k pi / 2 with pi / 2
           in three parts, the first two of 33 bits, k times either exact

   round   hi + lo and the radius scaled to units of the format's last place (g): the interval
           N + f +- R, N an integer, |f| <= 1; it rounds one way when no boundary (an integer when
           directed, a half integer to nearest) is within R of f, and N stays inside the binade. */

#include "1-primitives/bit/bit_cast.hpp"
#include "1-primitives/bit/countl_zero.hpp"
#include "1-primitives/config/compiler.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/math/impl/ball.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()

#include "1-primitives/math/impl/quick.hpp"
#include "1-primitives/math/impl/quick_tables.hpp"

/* Layer 1 calls nothing outside ca: no loop turned into memcpy or memset, no stack protector;
   double-double algorithms need every operation rounded on its own. */
#if ca_compiler(clang)
#	pragma clang attribute push(__attribute__((no_builtin, no_stack_protector)), apply_to = function)
#	pragma clang fp contract(off)
#else
#	pragma GCC optimize("no-tree-loop-distribute-patterns", "no-stack-protector", "fp-contract=off")
#endif

static constexpr ca::math::impl::fast F{};


// -- HELPERS ----------------------------------------------------------------

/* An upper bound of |x| over the ball. */
static auto bound(const ca::math::impl::quick& x) noexcept -> ca::f64 {
	return (ca::math::impl::absolute(x._hi) + ca::math::impl::absolute(x._lo) + x._rad) * ca::math::impl::QUICK_SAFE;
}

/* a + b, its error bounded by 2^-101 (|a| + |b|) rather than by the sum: cheaper, and as tight
   where the terms cannot cancel (a term of a series and a far smaller rest). */
static auto add_apart(const ca::math::impl::quick& a, const ca::math::impl::quick& b) noexcept -> ca::math::impl::quick {

	const ca::math::impl::twin s = ca::math::impl::two_sum(a._hi, b._hi);
	const ca::math::impl::twin z = ca::math::impl::fast_two_sum(s._hi, s._lo + (a._lo + b._lo));
	const ca::f64 size = ca::math::impl::absolute(a._hi) + ca::math::impl::absolute(b._hi);
	const ca::f64 rad = (a._rad + b._rad + size * 0x1p-101 + ca::math::impl::QUICK_TINY) * ca::math::impl::QUICK_SAFE;
	return ca::math::impl::settle(z, rad, a._valid && b._valid);
}

/* x with its radius grown by e, e computed to nearest. */
static auto widen_by(const ca::math::impl::quick& x, const ca::f64 e) noexcept -> ca::math::impl::quick {
	return {x._hi, x._lo, (x._rad + e * ca::math::impl::QUICK_SAFE) * ca::math::impl::QUICK_SAFE, x._valid};
}

/* x^k, an upper bound for the constants below. */
static constexpr auto power_bound(const ca::f64 x, const int k) noexcept -> ca::f64 {

	ca::f64 p = 1.0;
	for (int i = 0; i < k; ++i)
		p *= x;
	return p * (1.0 + 0x1p-40);
}

/* The largest arguments of the series, and the bounds of their remainders there. */
static constexpr ca::f64 EXP_ARGUMENT = 0.0055;
static constexpr ca::f64 EXP_REMAINDER = power_bound(EXP_ARGUMENT, 12) * 0x1p-28;
static constexpr ca::f64 ATANH_ARGUMENT = 0.006;
static constexpr ca::f64 ATANH_REMAINDER = power_bound(ATANH_ARGUMENT, 17) * 0x1p-4;
static constexpr ca::f64 ATAN_ARGUMENT = 0.008;
static constexpr ca::f64 ATAN_REMAINDER = power_bound(ATAN_ARGUMENT, 19) * 0x1p-4;
static constexpr ca::f64 SIN_REMAINDER = power_bound(ATAN_ARGUMENT, 15) * 0x1p-40;
static constexpr ca::f64 COS_REMAINDER = power_bound(ATAN_ARGUMENT, 14) * 0x1p-36;

/* sum of coeff[k] x^(k - first), k from first to last. The terms from split on are summed in
   doubles at x's midpoint h; their error is bounded by the rounding of the coefficients and of
   Horner's rule, (2 (last - split) + 4) u sum |c_k| r^(k - split), and by the spread of the ball,
   |x - h| sum (k - split) |c_k| r^(k - split - 1), r an upper bound of |x|. The terms below split
   are added in quick arithmetic. */
static auto series(const ca::math::impl::quick& x, const ca::f64 (*const coeff)[2], const int first, const int split, const int last) noexcept -> ca::math::impl::quick {

	const ca::f64 spread = ca::math::impl::absolute(x._lo) + x._rad;
	const ca::f64 r = ca::math::impl::absolute(x._hi) + spread;
	ca::f64 h = coeff[last][0];
	ca::f64 s0 = ca::math::impl::absolute(coeff[last][0]);
	ca::f64 s1 = 0.0;
	for (int k = last - 1; k >= split; --k) {
		 h = h * x._hi + coeff[k][0];
		s1 = s1 * r + s0;
		s0 = s0 * r + ca::math::impl::absolute(coeff[k][0]);
	}
	const ca::f64 terms = static_cast<ca::f64>(2 * (last - split) + 4);
	const ca::f64 error = (s0 * terms * 0x1p-53 + spread * s1 * (1.0 + 0x1p-40)) * ca::math::impl::QUICK_SAFE;
	ca::math::impl::quick p = {h, 0.0, error, x._valid};
	for (int k = split - 1; k >= first; --k)
		p = add_apart(ca::math::impl::mul(p, x, F), ca::math::impl::quick_constant(coeff[k]));
	return p;
}

/* e^r - 1, |r| at most EXP_ARGUMENT. */
static auto expm1_series(const ca::math::impl::quick& r) noexcept -> ca::math::impl::quick {

	if (!(bound(r) <= EXP_ARGUMENT))
		return ca::math::impl::quick_invalid();
	const ca::math::impl::quick p = ca::math::impl::mul(series(r, ca::math::impl::QUICK_EXP_COEFF, 1, 5, 11), r, F);
	return widen_by(p, EXP_REMAINDER);
}

/* x (1 + x^2 sum coeff[k] x^(2k - 2)), k from 1 to last, the remainder below bound. */
static auto odd_series(const ca::math::impl::quick& x, const ca::f64 (*const coeff)[2], const int last, const ca::f64 remainder) noexcept -> ca::math::impl::quick {

	const ca::math::impl::quick x2 = ca::math::impl::mul(x, x, F);
	const ca::math::impl::quick h = ca::math::impl::mul(x2, series(x2, coeff, 1, 3, last), F);
	return widen_by(ca::math::impl::mul(x, add_apart(ca::math::impl::one(F), h), F), remainder);
}

/* atanh z, |z| at most ATANH_ARGUMENT. */
static auto atanh_series(const ca::math::impl::quick& z) noexcept -> ca::math::impl::quick {

	if (!(bound(z) <= ATANH_ARGUMENT))
		return ca::math::impl::quick_invalid();
	return odd_series(z, ca::math::impl::QUICK_ATANH_COEFF, 7, ATANH_REMAINDER);
}

/* atan d, |d| at most ATAN_ARGUMENT. */
static auto atan_series(const ca::math::impl::quick& d) noexcept -> ca::math::impl::quick {

	if (!(bound(d) <= ATAN_ARGUMENT))
		return ca::math::impl::quick_invalid();
	return odd_series(d, ca::math::impl::QUICK_ATAN_COEFF, 8, ATAN_REMAINDER);
}

/* sin r and cos r, |r| below 51.5 / 64. */
static auto sine_cosine(const ca::math::impl::quick& r, ca::math::impl::quick& sine, ca::math::impl::quick& cosine) noexcept -> void {

	const ca::math::impl::quick a = ca::math::impl::abs(r);
	const ca::f64 jd = ca::math::impl::nearest_double(a._hi * 64.0);
	const int j = r._valid && jd <= 51.0 ? static_cast<int>(jd) : 0;
	const ca::math::impl::quick d = j == 0 ? a : ca::math::impl::sub(a, ca::math::impl::quick_double(jd / 64.0), F);
	if (!r._valid || !(jd <= 51.0) || !(bound(d) <= ATAN_ARGUMENT)) {
		  sine = ca::math::impl::quick_invalid();
		cosine = sine;
		return;
	}
	const ca::math::impl::quick one = ca::math::impl::one(F);
	const ca::math::impl::quick sd = odd_series(d, ca::math::impl::QUICK_SIN_COEFF, 6, SIN_REMAINDER);
	const ca::math::impl::quick d2 = ca::math::impl::mul(d, d, F);
	const ca::math::impl::quick cd = widen_by(ca::math::impl::mul(d2, series(d2, ca::math::impl::QUICK_COS_COEFF, 1, 3, 6), F), COS_REMAINDER);
	if (j == 0) {
		  sine = sd;
		cosine = add_apart(one, cd);
	} else {
		const ca::math::impl::quick s = ca::math::impl::quick_constant(ca::math::impl::QUICK_SIN[j]);
		const ca::math::impl::quick c = ca::math::impl::quick_constant(ca::math::impl::QUICK_COS[j]);
		  sine = add_apart(s, add_apart(ca::math::impl::mul(s, cd, F), ca::math::impl::mul(c, sd, F)));
		cosine = add_apart(c, add_apart(ca::math::impl::mul(c, cd, F), ca::math::impl::neg(ca::math::impl::mul(s, sd, F))));
	}
	if (r._hi < 0.0)
		sine = ca::math::impl::neg(sine);
}

/* e^x, or e^x - 1 when minus_one. */
static auto exponential(const ca::math::impl::quick& x, const bool minus_one) noexcept -> ca::math::impl::quick {

	if (!x._valid || !(ca::math::impl::absolute(x._hi) < 700.0))
		return ca::math::impl::quick_invalid();
	const ca::f64 kd = ca::math::impl::nearest_double(x._hi * ca::math::impl::QUICK_INV_LN2_64);
	const ca::i64 k = static_cast<ca::i64>(kd);
	const ca::math::impl::quick r = ca::math::impl::sub(x, ca::math::impl::mul(ca::math::impl::quick_double(kd), ca::math::impl::quick_constant(ca::math::impl::QUICK_LN2_64), F), F);
	const ca::math::impl::quick p = expm1_series(r);
	const int j = static_cast<int>(k & 63);
	const ca::i64 e = (k - j) / 64;
	const ca::math::impl::quick one = ca::math::impl::one(F);
	if (minus_one && j == 0 && e == 0)
		return p;
	const ca::math::impl::quick t = ca::math::impl::ldexp(ca::math::impl::quick_constant(ca::math::impl::QUICK_EXP2[j]), e);
	if (minus_one && (e == 0 || e == -1))
		return add_apart(ca::math::impl::sub(t, one, F), ca::math::impl::mul(t, p, F));
	const ca::math::impl::quick v = add_apart(t, ca::math::impl::mul(t, p, F));
	return minus_one ? ca::math::impl::sub(v, one, F) : v;
}


// -- CONSTANTS --------------------------------------------------------------

auto ca::math::impl::pi(ca::math::impl::fast) noexcept -> ca::math::impl::quick {
	return ca::math::impl::quick_constant(ca::math::impl::QUICK_PI);
}

auto ca::math::impl::ln2(ca::math::impl::fast) noexcept -> ca::math::impl::quick {
	return ca::math::impl::quick_constant(ca::math::impl::QUICK_LN2);
}

auto ca::math::impl::ln10(ca::math::impl::fast) noexcept -> ca::math::impl::quick {
	return ca::math::impl::quick_constant(ca::math::impl::QUICK_LN10);
}

auto ca::math::impl::ln_sqrt_2pi(ca::math::impl::fast) noexcept -> ca::math::impl::quick {
	return ca::math::impl::quick_constant(ca::math::impl::QUICK_LN_SQRT_2PI);
}

auto ca::math::impl::two_over_sqrt_pi(ca::math::impl::fast) noexcept -> ca::math::impl::quick {
	return ca::math::impl::quick_constant(ca::math::impl::QUICK_TWO_OVER_SQRT_PI);
}

auto ca::math::impl::stirling(const int k, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

	if (k < 1 || k > 48)
		return ca::math::impl::quick_invalid();
	return ca::math::impl::quick_constant(ca::math::impl::QUICK_STIRLING[k - 1]);
}

auto ca::math::impl::from_limbs(const ca::u64* const buffer, const int w, const ca::i64 scale, const bool negative, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

	int h = w - 1;
	while (h >= 0 && buffer[h] == 0U)
		--h;
	if (h < 0)
		return ca::math::impl::zero(F);
	const int z = ca::countl_zero(buffer[h]);
	const auto limb = [&](const int i) -> ca::u64 { return i >= 0 ? buffer[i] : 0U; };
	const ca::u64 top = z == 0 ? buffer[h] : (buffer[h] << z | limb(h - 1) >> (64 - z));
	const ca::u64 next = z == 0 ? limb(h - 1) : (limb(h - 1) << z | limb(h - 2) >> (64 - z));
	const ca::i64 e = ca::i64{64} * h + (64 - z) + scale;
	const ca::math::impl::quick a = ca::math::impl::exact(top, e - 64, negative, F);
	const ca::math::impl::quick b = ca::math::impl::exact(next, e - 128, negative, F);
	return ca::math::impl::widen(ca::math::impl::add(a, b, F), e - 128);
}


// -- ROUNDING ---------------------------------------------------------------

/* v 2^k, k from -2044 to 2046, exact when v 2^k is normal. */
static auto scaled(const ca::f64 v, const int k) noexcept -> ca::f64 {

	const int half = k / 2;
	return v * ca::math::impl::power_of_two(half) * ca::math::impl::power_of_two(k - half);
}

auto ca::math::impl::round(const ca::math::impl::quick& x, ca::math::impl::fast, const ca::math::impl::format f, const ca::math::impl::rounding mode, ca::math::impl::rounded& out) noexcept -> bool {

	if (!x._valid || x._hi == 0.0)
		return false;
	const bool negative = x._hi < 0.0;
	const ca::f64 hi = ca::math::impl::absolute(x._hi);
	const ca::f64 lo = negative ? -x._lo : x._lo;
	const ca::u64 field = ca::bit_cast<ca::u64>(hi) >> 52U;
	if (field == 0U || field == 0x7FFU)
		return false;
	const int e = static_cast<int>(field) - 1022;
	if (e - 1 < f._min_exponent || e - 1 > f._max_exponent)
		return false;
	const int p = f._precision;
	const ca::f64 a = scaled(hi, p - e);
	const ca::f64 b = scaled(lo, p - e);
	const ca::f64 radius = (scaled(x._rad, p - e) + 0x1p-52) * ca::math::impl::QUICK_SAFE;
	if (!(ca::math::impl::absolute(b) < 0x1p50) || !(radius < 0.25))
		return false;
	const ca::f64 ai = ca::math::impl::nearest_double(a);
	const ca::f64 bi = ca::math::impl::nearest_double(b);
	const ca::f64 fraction = (a - ai) + (b - bi);
	const ca::u64 base = static_cast<ca::u64>(ai) + static_cast<ca::u64>(static_cast<ca::i64>(bi));
	const ca::u64 least = ca::u64{1} << (p - 1);
	const ca::u64 most = p == 64 ? ~ca::u64{0} : (ca::u64{1} << p) - 1U;
	if (base <= least || base >= most)
		return false;
	ca::u64 s = 0U;
	if (mode == ca::math::impl::rounding::nearest) {
		if (ca::math::impl::absolute(fraction) + radius < 0.5)
			s = base;
		else if (fraction - radius > 0.5 && fraction + radius < 1.5)
			s = base + 1U;
		else if (fraction + radius < -0.5 && fraction - radius > -1.5)
			s = base - 1U;
		else
			return false;
	} else {
		ca::u64 floor = 0U;
		if (fraction > radius && fraction + radius < 1.0)
			floor = base;
		else if (fraction < -radius && fraction - radius > -1.0)
			floor = base - 1U;
		else
			return false;
		const bool away = (mode == ca::math::impl::rounding::up && !negative) || (mode == ca::math::impl::rounding::down && negative);
		s = away ? floor + 1U : floor;
	}
	out = {s, e - p, negative, false, true, false};
	return true;
}


// -- ELEMENTARY -------------------------------------------------------------

auto ca::math::impl::one(ca::math::impl::fast) noexcept -> ca::math::impl::quick {
	return {1.0, 0.0, 0.0, true};
}

auto ca::math::impl::mul_signed(const ca::math::impl::quick& a, const ca::i64 k, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

	if (k < 0)
		return ca::math::impl::neg(ca::math::impl::mul_integer(a, ca::u64{0} - static_cast<ca::u64>(k), F));
	return ca::math::impl::mul_integer(a, static_cast<ca::u64>(k), F);
}

auto ca::math::impl::exp(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick {
	return exponential(x, false);
}

auto ca::math::impl::expm1(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick {
	return exponential(x, true);
}

auto ca::math::impl::log(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

	if (!x._valid || !(x._hi > 0.0) || !ca::math::impl::is_signed(x, F))
		return ca::math::impl::quick_invalid();
	ca::i64 e = ca::math::impl::binade(x._hi) - 1;
	ca::math::impl::quick m = ca::math::impl::ldexp(x, -e);
	if (m._hi >= 0x1.6a09e667f3bcdp+0) {
		m = ca::math::impl::ldexp(m, -1);
		++e;
	}
	const int j = static_cast<int>(ca::math::impl::nearest_double((m._hi - 1.0) * 64.0));
	if (j < ca::math::impl::QUICK_LOG_LOW || j > ca::math::impl::QUICK_LOG_LOW + 46)
		return ca::math::impl::quick_invalid();
	const int i = j - ca::math::impl::QUICK_LOG_LOW;
	const ca::math::impl::quick one = ca::math::impl::one(F);
	const ca::math::impl::quick scaled_m = j == 0 ? m : ca::math::impl::mul(m, ca::math::impl::quick_double(ca::math::impl::QUICK_LOG_INV[i]), F);
	const ca::math::impl::quick t = ca::math::impl::sub(scaled_m, one, F);
	const ca::math::impl::quick z = ca::math::impl::div(t, ca::math::impl::add(ca::math::impl::quick_double(2.0), t, F), F);
	ca::math::impl::quick s = ca::math::impl::ldexp(atanh_series(z), 1);
	if (j != 0)
		s = add_apart(ca::math::impl::quick_constant(ca::math::impl::QUICK_LOG[i]), s);
	if (e != 0)
		s = add_apart(ca::math::impl::mul_signed(ca::math::impl::ln2(F), e, F), s);
	return s;
}

auto ca::math::impl::log1p(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

	if (!x._valid)
		return x;
	if (ca::math::impl::absolute(x._hi) < 0x1p-7) {
		const ca::math::impl::quick z = ca::math::impl::div(x, ca::math::impl::add(ca::math::impl::quick_double(2.0), x, F), F);
		return ca::math::impl::ldexp(atanh_series(z), 1);
	}
	return ca::math::impl::log(ca::math::impl::add(ca::math::impl::one(F), x, F), F);
}

auto ca::math::impl::atan(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

	if (!x._valid)
		return x;
	if (x._hi == 0.0)
		return {0.0, 0.0, bound(x), true};
	const ca::math::impl::quick one = ca::math::impl::one(F);
	ca::math::impl::quick a = ca::math::impl::abs(x);
	const bool invert = a._hi > 1.0;
	if (invert)
		a = ca::math::impl::div(one, a, F);
	const ca::f64 jd = ca::math::impl::nearest_double(a._hi * 64.0);
	if (!a._valid || !(jd <= 64.0))
		return ca::math::impl::quick_invalid();
	const int j = static_cast<int>(jd);
	ca::math::impl::quick out{};
	if (j == 0) {
		out = atan_series(a);
	} else {
		const ca::math::impl::quick c = ca::math::impl::quick_double(jd / 64.0);
		const ca::math::impl::quick d = ca::math::impl::div(ca::math::impl::sub(a, c, F), ca::math::impl::add(one, ca::math::impl::mul(a, c, F), F), F);
		out = add_apart(ca::math::impl::quick_constant(ca::math::impl::QUICK_ATAN[j]), atan_series(d));
	}
	if (invert)
		out = ca::math::impl::sub(ca::math::impl::ldexp(ca::math::impl::pi(F), -1), out, F);
	return x._hi < 0.0 ? ca::math::impl::neg(out) : out;
}

auto ca::math::impl::atan2(const ca::math::impl::quick& y, const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

	if (!y._valid || !x._valid)
		return ca::math::impl::quick_invalid();
	const ca::math::impl::quick half_pi = ca::math::impl::ldexp(ca::math::impl::pi(F), -1);
	if (x._hi == 0.0)
		return y._hi < 0.0 ? ca::math::impl::neg(half_pi) : half_pi;
	if (ca::math::impl::compare(ca::math::impl::abs(y), ca::math::impl::abs(x), F) <= 0) {
		const ca::math::impl::quick a = ca::math::impl::atan(ca::math::impl::div(y, x, F), F);
		if (!(x._hi < 0.0))
			return a;
		const ca::math::impl::quick pi = ca::math::impl::pi(F);
		return y._hi < 0.0 ? ca::math::impl::sub(a, pi, F) : ca::math::impl::add(a, pi, F);
	}
	const ca::math::impl::quick a = ca::math::impl::atan(ca::math::impl::div(x, y, F), F);
	return ca::math::impl::sub(y._hi < 0.0 ? ca::math::impl::neg(half_pi) : half_pi, a, F);
}

auto ca::math::impl::sin_reduced(const ca::math::impl::quick& r, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

	ca::math::impl::quick sine{};
	ca::math::impl::quick cosine{};
	sine_cosine(r, sine, cosine);
	return sine;
}

auto ca::math::impl::cos_reduced(const ca::math::impl::quick& r, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

	ca::math::impl::quick sine{};
	ca::math::impl::quick cosine{};
	sine_cosine(r, sine, cosine);
	return cosine;
}

auto ca::math::impl::reduce_half_pi(const ca::u64 m, const ca::i64 e, const bool negative, ca::math::impl::fast, int& quadrant) noexcept -> ca::math::impl::quick {

	quadrant = 0;
	const ca::math::impl::quick x = ca::math::impl::exact(m, e, false, F);
	if (!x._valid || !(x._hi < 0x1p20))
		return ca::math::impl::quick_invalid();
	ca::math::impl::quick r = x;
	int q = 0;
	if (x._hi >= 0.78) {
		const ca::f64 k = ca::math::impl::nearest_double(x._hi * 0x1.45f306dc9c883p-1);
		const ca::math::impl::quick r1 = ca::math::impl::add(x, ca::math::impl::quick_double(-k * ca::math::impl::QUICK_PIO2_1), F);
		const ca::math::impl::quick r2 = ca::math::impl::add(r1, ca::math::impl::quick_double(-k * ca::math::impl::QUICK_PIO2_2), F);
		r = ca::math::impl::sub(r2, ca::math::impl::mul(ca::math::impl::quick_double(k), ca::math::impl::quick_constant(ca::math::impl::QUICK_PIO2_3), F), F);
		q = static_cast<int>(static_cast<ca::i64>(k) & 3);
	}
	if (negative) {
		q = (4 - q) & 3;
		r = ca::math::impl::neg(r);
	}
	quadrant = q;
	return r;
}

#if ca_compiler(clang)
#	pragma clang attribute pop
#endif

#endif
