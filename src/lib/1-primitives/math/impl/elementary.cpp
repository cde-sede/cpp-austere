/* Series and reductions on balls. Each series stops once a term falls 64 n + 4 bits below the
   sum, then widens the sum by a bound of every term left: the next term of an alternating
   series, or a geometric bound of the rest when the ratio is below 1/2.

   exp     x = k ln 2 + r, expm1(r) from its Taylor series at r 2^-(8 + n), then u (u + 2) per
           halving, which keeps the relative error of u; e^x = 2^k (1 + u)
   log     x = 2^e m, m in [1 / sqrt 2, sqrt 2), ln m = 2 atanh((m - 1) / (m + 1))
   atan    1 / x above 1, then x / (1 + sqrt(1 + x^2)) halving the angle until x is below 1/8
   sin cos Taylor series of r, |r| at most pi / 4
   reduce  Payne and Hanek: m times the bits of 2 / pi that matter modulo 4, 64 n + 192 of them */

#include "1-primitives/bit/countl_zero.hpp"
#include "1-primitives/config/compiler.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/math/impl/ball.hpp"
#include "1-primitives/math/impl/elementary.hpp"
#include "1-primitives/math/impl/math_tables.hpp"

/* Layer 1 calls nothing outside ca: no loop turned into memcpy or memset, no stack protector. */
#if ca_compiler(clang)
#	pragma clang attribute push(__attribute__((no_builtin, no_stack_protector)), apply_to = function)
#else
#	pragma GCC optimize("no-tree-loop-distribute-patterns", "no-stack-protector")
#endif

static constexpr int SERIES_LIMIT = 100000;


// -- HELPERS ----------------------------------------------------------------

static auto is_exact_zero(const ca::math::impl::ball& b, const int n) noexcept -> bool {
	return b._mid._limbs[n - 1] == 0U && b._rad._m == 0U;
}

/* The sum is done once term is far below it. */
static auto negligible(const ca::math::impl::ball& term, const ca::math::impl::ball& sum, const int n) noexcept -> bool {
	return is_exact_zero(term, n) || ca::math::impl::magnitude(term, n) < ca::math::impl::magnitude(sum, n) - ca::i64{64} * n - 4;
}

/* sum widened by a bound of term, the remainder of the series. */
static auto tail(const ca::math::impl::ball& sum, const ca::math::impl::ball& term, const int n) noexcept -> ca::math::impl::ball {
	return is_exact_zero(term, n) ? sum : ca::math::impl::widen(sum, ca::math::impl::magnitude(term, n));
}

/* A ball of zero holding every value of b, for a function below |b| in magnitude near zero. */
static auto around_zero(const ca::math::impl::ball& b, const int n, const int extra) noexcept -> ca::math::impl::ball {
	return is_exact_zero(b, n) ? b : ca::math::impl::widen(ca::math::impl::zero(), ca::math::impl::magnitude(b, n) + extra);
}

static auto is_zero_mid(const ca::math::impl::ball& b, const int n) noexcept -> bool {
	return b._mid._limbs[n - 1] == 0U;
}

static auto invalid_of(const ca::math::impl::ball& b) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out = b;
	out._valid = false;
	return out;
}

/* e^r - 1, |r| below 1. */
static auto expm1_small(const ca::math::impl::ball& r, const int n) noexcept -> ca::math::impl::ball {

	if (is_zero_mid(r, n))
		return around_zero(r, n, 1);
	if (ca::math::impl::magnitude(r, n) > 0)
		return invalid_of(r);
	const int s = 8 + n;
	const ca::math::impl::ball x = ca::math::impl::ldexp(r, -s);
	ca::math::impl::ball sum = x;
	ca::math::impl::ball term = x;
	for (ca::u64 i = 2U; i < SERIES_LIMIT; ++i) {
		term = ca::math::impl::div_integer(ca::math::impl::mul(term, x, n), i, n);
		 sum = ca::math::impl::add(sum, term, n);
		if (negligible(term, sum, n))
			break;
	}
	sum = tail(sum, term, n);
	const ca::math::impl::ball two = ca::math::impl::integer(2U, n);
	for (int i = 0; i < s; ++i)
		sum = ca::math::impl::mul(sum, ca::math::impl::add(sum, two, n), n);
	return sum;
}

/* atanh z, |z| below 1/2. */
static auto atanh_series(const ca::math::impl::ball& z, const int n) noexcept -> ca::math::impl::ball {

	if (is_zero_mid(z, n))
		return around_zero(z, n, 1);
	if (ca::math::impl::magnitude(z, n) > -1)
		return invalid_of(z);
	const ca::math::impl::ball z2 = ca::math::impl::mul(z, z, n);
	ca::math::impl::ball sum = z;
	ca::math::impl::ball power = z;
	for (ca::u64 k = 1U; k < SERIES_LIMIT; ++k) {
		power = ca::math::impl::mul(power, z2, n);
		  sum = ca::math::impl::add(sum, ca::math::impl::div_integer(power, 2U * k + 1U, n), n);
		if (negligible(power, sum, n))
			break;
	}
	return tail(sum, power, n);
}


// -- ELEMENTARY -------------------------------------------------------------

auto ca::math::impl::one(const int n) noexcept -> ca::math::impl::ball {
	return ca::math::impl::integer(1U, n);
}

auto ca::math::impl::mul_signed(const ca::math::impl::ball& a, const ca::i64 k, const int n) noexcept -> ca::math::impl::ball {

	if (k == 0)
		return ca::math::impl::zero();
	if (k < 0)
		return ca::math::impl::neg(ca::math::impl::mul_integer(a, ca::u64{0U} - static_cast<ca::u64>(k), n));
	return ca::math::impl::mul_integer(a, static_cast<ca::u64>(k), n);
}

auto ca::math::impl::exp(const ca::math::impl::ball& x, const int n) noexcept -> ca::math::impl::ball {

	if (!x._valid)
		return x;
	const ca::math::impl::ball ln2 = ca::math::impl::ln2(n);
	ca::i64 k = 0;
	if (!ca::math::impl::nearest_integer(ca::math::impl::div(x, ln2, n), n, k)) {
		ca::math::impl::ball out = x;
		out._valid = false;
		return out;
	}
	const ca::math::impl::ball r = ca::math::impl::sub(x, ca::math::impl::mul_signed(ln2, k, n), n);
	return ca::math::impl::ldexp(ca::math::impl::add(ca::math::impl::one(n), expm1_small(r, n), n), k);
}

auto ca::math::impl::expm1(const ca::math::impl::ball& x, const int n) noexcept -> ca::math::impl::ball {

	if (ca::math::impl::magnitude(x, n) <= 0)
		return expm1_small(x, n);
	return ca::math::impl::sub(ca::math::impl::exp(x, n), ca::math::impl::one(n), n);
}

auto ca::math::impl::log(const ca::math::impl::ball& x, const int n) noexcept -> ca::math::impl::ball {

	if (!x._valid || x._mid._negative || !ca::math::impl::is_signed(x, n)) {
		ca::math::impl::ball out = x;
		out._valid = false;
		return out;
	}
	ca::i64 e = x._mid._exponent;
	ca::math::impl::ball m = ca::math::impl::ldexp(x, -e);
	if (m._mid._limbs[n - 1] < 0xB504F333F9DE6484U) {
		m = ca::math::impl::ldexp(m, 1);
		--e;
	}
	const ca::math::impl::ball one = ca::math::impl::one(n);
	const ca::math::impl::ball z = ca::math::impl::div(ca::math::impl::sub(m, one, n), ca::math::impl::add(m, one, n), n);
	return ca::math::impl::add(ca::math::impl::mul_signed(ca::math::impl::ln2(n), e, n), ca::math::impl::ldexp(atanh_series(z, n), 1), n);
}

auto ca::math::impl::log1p(const ca::math::impl::ball& x, const int n) noexcept -> ca::math::impl::ball {

	if (ca::math::impl::magnitude(x, n) <= -2) {
		const ca::math::impl::ball z = ca::math::impl::div(x, ca::math::impl::add(ca::math::impl::integer(2U, n), x, n), n);
		return ca::math::impl::ldexp(atanh_series(z, n), 1);
	}
	return ca::math::impl::log(ca::math::impl::add(ca::math::impl::one(n), x, n), n);
}

auto ca::math::impl::atan(const ca::math::impl::ball& x, const int n) noexcept -> ca::math::impl::ball {

	if (!x._valid)
		return x;
	if (is_zero_mid(x, n))
		return around_zero(x, n, 0);
	const bool negative = x._mid._negative;
	const ca::math::impl::ball one = ca::math::impl::one(n);
	ca::math::impl::ball a = ca::math::impl::abs(x);
	const bool invert = ca::math::impl::compare(a, one, n) > 0;
	if (invert)
		a = ca::math::impl::div(one, a, n);
	int halvings = 0;
	while (a._valid && a._mid._exponent > -3) {
		a = ca::math::impl::div(a, ca::math::impl::add(one, ca::math::impl::sqrt(ca::math::impl::add(one, ca::math::impl::mul(a, a, n), n), n), n), n);
		++halvings;
	}
	if (!a._valid || ca::math::impl::magnitude(a, n) > -2)
		return invalid_of(a);
	const ca::math::impl::ball a2 = ca::math::impl::mul(a, a, n);
	ca::math::impl::ball sum = a;
	ca::math::impl::ball power = a;
	for (ca::u64 k = 1U; k < SERIES_LIMIT; ++k) {
		power = ca::math::impl::mul(power, a2, n);
		const ca::math::impl::ball term = ca::math::impl::div_integer(power, 2U * k + 1U, n);
		sum = (k & 1U) != 0U ? ca::math::impl::sub(sum, term, n) : ca::math::impl::add(sum, term, n);
		if (negligible(power, sum, n))
			break;
	}
	ca::math::impl::ball out = ca::math::impl::ldexp(tail(sum, power, n), halvings);
	if (invert)
		out = ca::math::impl::sub(ca::math::impl::ldexp(ca::math::impl::pi(n), -1), out, n);
	return negative ? ca::math::impl::neg(out) : out;
}

auto ca::math::impl::atan2(const ca::math::impl::ball& y, const ca::math::impl::ball& x, const int n) noexcept -> ca::math::impl::ball {

	const ca::math::impl::ball half_pi = ca::math::impl::ldexp(ca::math::impl::pi(n), -1);
	if (is_zero_mid(x, n))
		return y._mid._negative ? ca::math::impl::neg(half_pi) : half_pi;
	if (ca::math::impl::compare(ca::math::impl::abs(y), ca::math::impl::abs(x), n) <= 0) {
		const ca::math::impl::ball a = ca::math::impl::atan(ca::math::impl::div(y, x, n), n);
		if (!x._mid._negative)
			return a;
		const ca::math::impl::ball pi = ca::math::impl::pi(n);
		return y._mid._negative ? ca::math::impl::sub(a, pi, n) : ca::math::impl::add(a, pi, n);
	}
	const ca::math::impl::ball a = ca::math::impl::atan(ca::math::impl::div(x, y, n), n);
	return ca::math::impl::sub(y._mid._negative ? ca::math::impl::neg(half_pi) : half_pi, a, n);
}

auto ca::math::impl::sin_reduced(const ca::math::impl::ball& r, const int n) noexcept -> ca::math::impl::ball {

	if (!r._valid)
		return r;
	if (is_zero_mid(r, n))
		return around_zero(r, n, 0);
	if (ca::math::impl::magnitude(r, n) > 1)
		return invalid_of(r);
	const ca::math::impl::ball r2 = ca::math::impl::mul(r, r, n);
	ca::math::impl::ball sum = r;
	ca::math::impl::ball term = r;
	for (ca::u64 k = 1U; k < SERIES_LIMIT; ++k) {
		term = ca::math::impl::div_integer(ca::math::impl::mul(term, r2, n), 2U * k * (2U * k + 1U), n);
		 sum =(k & 1U) != 0U ? ca::math::impl::sub(sum, term, n) : ca::math::impl::add(sum, term, n);
		if (negligible(term, sum, n))
			break;
	}
	return tail(sum, term, n);
}

auto ca::math::impl::cos_reduced(const ca::math::impl::ball& r, const int n) noexcept -> ca::math::impl::ball {

	if (!r._valid || ca::math::impl::magnitude(r, n) > 1)
		return invalid_of(r);
	const ca::math::impl::ball r2 = ca::math::impl::mul(r, r, n);
	ca::math::impl::ball sum = ca::math::impl::one(n);
	ca::math::impl::ball term = sum;
	for (ca::u64 k = 1U; k < SERIES_LIMIT; ++k) {
		term = ca::math::impl::div_integer(ca::math::impl::mul(term, r2, n), (2U * k - 1U) * (2U * k), n);
		 sum =(k & 1U) != 0U ? ca::math::impl::sub(sum, term, n) : ca::math::impl::add(sum, term, n);
		if (negligible(term, sum, n))
			break;
	}
	return tail(sum, term, n);
}


// -- REDUCTION --------------------------------------------------------------

/* 64 bits of 2 / pi from bit g after the point (bit 0 is 2^-1), most significant first. */
static auto two_over_pi_bits(const ca::i64 g) noexcept -> ca::u64 {

	const ca::i64 limb = g / 64;
	const int offset = static_cast<int>(g % 64);
	const ca::u64 high = ca::math::impl::TWO_OVER_PI[limb];
	if (offset == 0)
		return high;
	return high << offset | ca::math::impl::TWO_OVER_PI[limb + 1] >> (64 - offset);
}

auto ca::math::impl::reduce_half_pi(const ca::u64 m, const ca::i64 e, const bool negative, const int n, int& quadrant) noexcept -> ca::math::impl::ball {

	quadrant = 0;
	if (m == 0U)
		return ca::math::impl::zero();
	const int width = 64 - ca::countl_zero(m);
	if (e + width <= -1)
		return ca::math::impl::exact(m, e, negative, n);
	constexpr int MAX = 40;
	const int count = n + 3;
	const ca::i64 length = ca::i64{64} * count;
	const ca::i64 first = e - 1 > 1 ? e - 1 : 1;
	ca::u64 window[MAX];
	for (int j = 0; j < count; ++j)
		window[j] = two_over_pi_bits(first - 1 + length - ca::i64{64} * (j + 1));
	ca::u64 product[MAX];
	ca::math::impl::clear(product, count + 2);
	ca::u64 carry = 0U;
	for (int j = 0; j < count; ++j) {
		const ca::math::impl::wide t = static_cast<ca::math::impl::wide>(window[j]) * m + carry;
		product[j] = static_cast<ca::u64>(t);
		     carry = static_cast<ca::u64>(t >> 64U);
	}
	product[count] = carry;
	const ca::i64 fraction = first + length - 1 - e;
	const auto bit = [&](const ca::i64 i) -> ca::u64 { return product[i / 64] >> (i % 64) & 1U; };
	int q = static_cast<int>(bit(fraction) | bit(fraction + 1) << 1U);
	const bool upper = bit(fraction - 1) != 0U;
	const int w = static_cast<int>(fraction / 64) + 1;
	ca::u64 part[MAX];
	for (int i = 0; i < w; ++i)
		part[i] = product[i];
	part[w - 1] &= (ca::u64{1} << (fraction % 64)) - 1U;
	if (fraction % 64 == 0)
		part[w - 1] = 0U;
	if (upper) {
		q = (q + 1) & 3;
		ca::u64 full[MAX];
		ca::math::impl::clear(full, w);
		full[fraction / 64] = ca::u64{1} << (fraction % 64);
		ca::u64 borrow = 0U;
		for (int i = 0; i < w; ++i) {
			const ca::u64 a = full[i];
			const ca::u64 b = part[i];
			full[i] = a - b - borrow;
			 borrow =(a < b || (a == b && borrow != 0U)) ? 1U : 0U;
		}
		for (int i = 0; i < w; ++i)
			part[i] = full[i];
	}
	ca::math::impl::ball t = ca::math::impl::widen(ca::math::impl::from_limbs(part, w, -fraction, upper, n), 66 - length);
	ca::math::impl::ball r = ca::math::impl::mul(t, ca::math::impl::ldexp(ca::math::impl::pi(n), -1), n);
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
