/* Ball arithmetic on little-endian limbs: a real at precision n keeps its top bit in
   _limbs[n - 1] bit 63. Every result goes through pack, which normalizes an exact integer times a
   power of two, truncates it to n limbs and adds what it dropped to the error radius. Radii are
   32-bit significands rounded up; their own errors only ever enlarge the ball. */

#include "1-primitives/bit/countl_zero.hpp"
#include "1-primitives/bit/countr_zero.hpp"
#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/compiler.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/math/impl/ball.hpp"
#include "1-primitives/math/impl/math_tables.hpp"

/* Layer 1 calls nothing outside ca: no loop turned into memcpy or memset, no stack protector
   (its failure handler is libc's or libca_runtime's). */
#if ca_compiler(clang)
#	pragma clang attribute push(__attribute__((no_builtin, no_stack_protector)), apply_to = function)
#else
#	pragma GCC optimize("no-tree-loop-distribute-patterns", "no-stack-protector")
#endif

static constexpr int WORK = 2 * ca::math::impl::REAL_LIMBS + 4;


// -- RADIUS -----------------------------------------------------------------

static auto radius_up(ca::u64 m, ca::i64 e) noexcept -> ca::math::impl::radius {

	if (m == 0U)
		return {0U, 0};
	const int width = 64 - ca::countl_zero(m);
	if (width <= 32)
		return {m, e};
	const int s = width - 32;
	const bool lost = (m & ((ca::u64{1} << s) - 1U)) != 0U;
	m >>= s;
	e += s;
	if (lost && ++m >> 32U != 0U) {
		m >>= 1U;
		++e;
	}
	return {m, e};
}

static auto radius_down(ca::u64 m, ca::i64 e) noexcept -> ca::math::impl::radius {

	if (m == 0U)
		return {0U, 0};
	const int width = 64 - ca::countl_zero(m);
	if (width <= 32)
		return {m, e};
	return {m >> (width - 32), e + (width - 32)};
}

static auto radius_add(ca::math::impl::radius a, ca::math::impl::radius b) noexcept -> ca::math::impl::radius {

	if (a._m == 0U)
		return b;
	if (b._m == 0U)
		return a;
	if (a._e < b._e) {
		const ca::math::impl::radius t = a;
		a = b;
		b = t;
	}
	const ca::i64 d = a._e - b._e;
	if (d >= 32)
		return radius_up(a._m + 1U, a._e);
	return radius_up((a._m << d) + b._m, b._e);
}

static auto radius_mul(const ca::math::impl::radius a, const ca::math::impl::radius b) noexcept -> ca::math::impl::radius {

	if (a._m == 0U || b._m == 0U)
		return {0U, 0};
	return radius_up(a._m * b._m, a._e + b._e);
}

static auto radius_pow2(const ca::i64 e) noexcept -> ca::math::impl::radius {
	return {1U, e};
}

static auto radius_div_up(const ca::math::impl::radius a, const ca::math::impl::radius b) noexcept -> ca::math::impl::radius {

	if (a._m == 0U)
		return {0U, 0};
	return radius_up(((a._m << 32U) + b._m - 1U) / b._m, a._e - b._e - 32);
}

/* A lower bound of a - b, zero when it may not be positive. */
static auto radius_sub_down(const ca::math::impl::radius a, const ca::math::impl::radius b) noexcept -> ca::math::impl::radius {

	if (b._m == 0U || a._m == 0U)
		return a;
	if (a._e >= b._e) {
		const ca::i64 d = a._e - b._e;
		if (d >= 32)
			return a._m > 1U ? radius_down(a._m - 1U, a._e) : ca::math::impl::radius{0U, 0};
		const ca::u64 x = a._m << d;
		return x > b._m ? radius_down(x - b._m, b._e) : ca::math::impl::radius{0U, 0};
	}
	const ca::i64 d = b._e - a._e;
	if (d >= 32)
		return {0U, 0};
	const ca::u64 y = b._m << d;
	return a._m > y ? radius_down(a._m - y, a._e) : ca::math::impl::radius{0U, 0};
}

static auto is_zero_real(const ca::math::impl::real& x, const int n) noexcept -> bool {
	return x._limbs[n - 1] == 0U;
}

static auto radius_upper(const ca::math::impl::real& x, const int n) noexcept -> ca::math::impl::radius {

	if (is_zero_real(x, n))
		return {0U, 0};
	return radius_up((x._limbs[n - 1] >> 32U) + 1U, x._exponent - 32);
}

static auto radius_lower(const ca::math::impl::real& x, const int n) noexcept -> ca::math::impl::radius {

	if (is_zero_real(x, n))
		return {0U, 0};
	return {x._limbs[n - 1] >> 32U, x._exponent - 32};
}


// -- LIMBS ------------------------------------------------------------------

/* The 64 bits of buffer starting at bit position, bits outside it zero. */
static auto bits_at(const ca::u64* buffer, const int w, const ca::i64 position) noexcept -> ca::u64 {

	const ca::i64 limb = position >= 0 ? position / 64 : (position - 63) / 64;
	const int shift = static_cast<int>(position - limb * 64);
	const ca::u64 low = limb >= 0 && limb < w ? buffer[limb] : 0U;
	if (shift == 0)
		return low;
	const ca::u64 high = limb + 1 >= 0 && limb + 1 < w ? buffer[limb + 1] : 0U;
	return low >> shift | high << (64 - shift);
}

/* Whether a bit of buffer below position is set. */
static auto any_below(const ca::u64* buffer, const int w, const ca::i64 position) noexcept -> bool {

	if (position <= 0)
		return false;
	const ca::i64 whole = position / 64 < w ? position / 64 : w;
	for (ca::i64 i = 0; i < whole; ++i)
		if (buffer[i] != 0U)
			return true;
	const int rest = static_cast<int>(position - whole * 64);
	return whole < w && rest > 0 && (buffer[whole] & ((ca::u64{1} << rest) - 1U)) != 0U;
}

/* buffer 2^scale, truncated to n limbs; the truncation added to error. */
static auto pack(const ca::u64* buffer, const int w, const ca::i64 scale, const bool negative, const int n, ca::math::impl::radius& error) noexcept -> ca::math::impl::real {

	ca::math::impl::real out{};
	int h = w - 1;
	while (h >= 0 && buffer[h] == 0U)
		--h;
	if (h < 0)
		return out;
	const ca::i64 total = ca::i64{64} * h + (64 - ca::countl_zero(buffer[h]));
	const ca::i64 shift = total - ca::i64{64} * n;
	for (int i = 0; i < n; ++i)
		out._limbs[i] = bits_at(buffer, w, shift + ca::i64{64} * i);
	out._exponent = total + scale;
	out._negative = negative;
	if (any_below(buffer, w, shift))
		error = radius_add(error, radius_pow2(out._exponent - ca::i64{64} * n));
	return out;
}

static auto compare_limbs(const ca::u64* a, const ca::u64* b, const int w) noexcept -> int {

	for (int i = w - 1; i >= 0; --i)
		if (a[i] != b[i])
			return a[i] < b[i] ? -1 : 1;
	return 0;
}

static auto add_limbs(ca::u64* a, const ca::u64* b, const int w) noexcept -> ca::u64 {

	ca::u64 carry = 0U;
	for (int i = 0; i < w; ++i) {
		const ca::math::impl::wide t = static_cast<ca::math::impl::wide>(a[i]) + b[i] + carry;
		 a[i] = static_cast<ca::u64>(t);
		carry = static_cast<ca::u64>(t >> 64U);
	}
	return carry;
}

static auto sub_limbs(ca::u64* a, const ca::u64* b, const int w) noexcept -> void {

	ca::u64 borrow = 0U;
	for (int i = 0; i < w; ++i) {
		const ca::u64 x = a[i];
		const ca::u64 t = x - b[i] - borrow;
		borrow = (x < b[i] || (x == b[i] && borrow != 0U)) ? 1U : 0U;
		  a[i] = t;
	}
}

static auto shift_left_one(ca::u64* a, const int w, const ca::u64 bit) noexcept -> void {

	ca::u64 carry = bit;
	for (int i = 0; i < w; ++i) {
		const ca::u64 next = a[i] >> 63U;
		 a[i] = a[i] << 1U | carry;
		carry = next;
	}
}

static auto shift_left_two(ca::u64* a, const int w, const ca::u64 bits) noexcept -> void {

	ca::u64 carry = bits;
	for (int i = 0; i < w; ++i) {
		const ca::u64 next = a[i] >> 62U;
		 a[i] = a[i] << 2U | carry;
		carry = next;
	}
}

static auto divide_wide(const ca::u64 high, const ca::u64 low, const ca::u64 divisor, ca::u64& remainder) noexcept -> ca::u64 {

#if ca_architecture(x86_64)
	ca::u64 quotient;
	asm("divq %4" : "=a"(quotient), "=d"(remainder) : "a"(low), "d"(high), "rm"(divisor) : "cc");
	return quotient;
#else
	const ca::math::impl::wide n = static_cast<ca::math::impl::wide>(high) << 64U | low;
	remainder = static_cast<ca::u64>(n % divisor);
	return static_cast<ca::u64>(n / divisor);
#endif
}


// -- REAL -------------------------------------------------------------------

static auto real_add(const ca::math::impl::real& a, const ca::math::impl::real& b, const int n, ca::math::impl::radius& error) noexcept -> ca::math::impl::real {

	if (is_zero_real(a, n))
		return b;
	if (is_zero_real(b, n))
		return a;
	const ca::math::impl::real* x = &a;
	const ca::math::impl::real* y = &b;
	if (x->_exponent < y->_exponent || (x->_exponent == y->_exponent && compare_limbs(x->_limbs, y->_limbs, n) < 0)) {
		x = &b;
		y = &a;
	}
	const int w = n + 2;
	ca::u64 big[WORK];
	ca::u64 small[WORK];
	ca::u64 placed[WORK];
	ca::math::impl::clear(big, w + 1);
	ca::math::impl::clear(placed, w);
	for (int i = 0; i < n; ++i)
		big[i + 2] = x->_limbs[i];
	const ca::i64 d = x->_exponent - y->_exponent;
	for (int i = 0; i < n; ++i)
		placed[i + 2] = y->_limbs[i];
	for (int i = 0; i < w; ++i)
		small[i] = bits_at(placed, w, d + ca::i64{64} * i);
	if (any_below(placed, w, d))
		error = radius_add(error, radius_pow2(x->_exponent - ca::i64{64} * w));
	const ca::i64 scale = x->_exponent - ca::i64{64} * w;
	if (x->_negative == y->_negative) {
		big[w] = add_limbs(big, small, w);
		return pack(big, w + 1, scale, x->_negative, n, error);
	}
	sub_limbs(big, small, w);
	return pack(big, w, scale, x->_negative, n, error);
}

static auto real_mul(const ca::math::impl::real& a, const ca::math::impl::real& b, const int n, ca::math::impl::radius& error) noexcept -> ca::math::impl::real {

	if (is_zero_real(a, n) || is_zero_real(b, n))
		return ca::math::impl::real{};
	ca::u64 product[WORK];
	ca::math::impl::clear(product, 2 * n);
	for (int i = 0; i < n; ++i) {
		ca::u64 carry = 0U;
		for (int j = 0; j < n; ++j) {
			const ca::math::impl::wide t = static_cast<ca::math::impl::wide>(a._limbs[i]) * b._limbs[j] + product[i + j] + carry;
			product[i + j] = static_cast<ca::u64>(t);
			         carry = static_cast<ca::u64>(t >> 64U);
		}
		product[i + n] = carry;
	}
	return pack(product, 2 * n, a._exponent + b._exponent - ca::i64{128} * n, a._negative != b._negative, n, error);
}

static auto real_mul_integer(const ca::math::impl::real& a, const ca::u64 k, const int n, ca::math::impl::radius& error) noexcept -> ca::math::impl::real {

	if (is_zero_real(a, n) || k == 0U)
		return ca::math::impl::real{};
	ca::u64 product[WORK];
	ca::u64 carry = 0U;
	for (int i = 0; i < n; ++i) {
		const ca::math::impl::wide t = static_cast<ca::math::impl::wide>(a._limbs[i]) * k + carry;
		product[i] = static_cast<ca::u64>(t);
		     carry = static_cast<ca::u64>(t >> 64U);
	}
	product[n] = carry;
	return pack(product, n + 1, a._exponent - ca::i64{64} * n, a._negative, n, error);
}

static auto real_div_integer(const ca::math::impl::real& a, const ca::u64 k, const int n, ca::math::impl::radius& error) noexcept -> ca::math::impl::real {

	if (is_zero_real(a, n))
		return a;
	ca::u64 quotient[WORK];
	ca::u64 remainder = 0U;
	for (int i = n - 1; i >= 0; --i)
		quotient[i + 1] = divide_wide(remainder, a._limbs[i], k, remainder);
	quotient[0] = divide_wide(remainder, 0U, k, remainder);
	const ca::i64 scale = a._exponent - ca::i64{64} * n - 64;
	if (remainder != 0U)
		error = radius_add(error, radius_pow2(scale));
	return pack(quotient, n + 1, scale, a._negative, n, error);
}

static auto real_div(const ca::math::impl::real& a, const ca::math::impl::real& b, const int n, ca::math::impl::radius& error) noexcept -> ca::math::impl::real {

	if (is_zero_real(a, n))
		return a;
	const int k = 64 * n + 64;
	const int w = n + 1;
	const int total = 64 * n + k;
	ca::u64 rest[WORK];
	ca::u64 divisor[WORK];
	ca::u64 quotient[WORK];
	ca::math::impl::clear(rest, w);
	ca::math::impl::clear(divisor, w);
	ca::math::impl::clear(quotient, (total + 63) / 64);
	for (int i = 0; i < n; ++i)
		divisor[i] = b._limbs[i];
	for (int i = total - 1; i >= 0; --i) {
		const int source = i - k;
		const ca::u64 bit = source >= 0 ? a._limbs[source / 64] >> (source % 64) & 1U : 0U;
		shift_left_one(rest, w, bit);
		if (compare_limbs(rest, divisor, w) >= 0) {
			sub_limbs(rest, divisor, w);
			quotient[i / 64] |= ca::u64{1} << (i % 64);
		}
	}
	const ca::i64 scale = a._exponent - b._exponent - k;
	bool exact = true;
	for (int i = 0; i < w; ++i)
		exact = exact && rest[i] == 0U;
	if (!exact)
		error = radius_add(error, radius_pow2(scale));
	return pack(quotient, (total + 63) / 64, scale, a._negative != b._negative, n, error);
}

static auto real_sqrt(const ca::math::impl::real& a, const int n, ca::math::impl::radius& error) noexcept -> ca::math::impl::real {

	if (is_zero_real(a, n))
		return a;
	const ca::i64 t = a._exponent - ca::i64{64} * n;
	int s = 64 * n + 128;
	if (((t - s) & 1) != 0)
		++s;
	const int bits = 64 * n + s;
	const int pairs = (bits + 1) / 2;
	const int w = n + 4;
	ca::u64 rest[WORK];
	ca::u64 root[WORK];
	ca::u64 trial[WORK];
	ca::math::impl::clear(rest, w);
	ca::math::impl::clear(root, w);
	ca::math::impl::clear(trial, w);
	for (int p = pairs - 1; p >= 0; --p) {
		const int low = 2 * p - s;
		ca::u64 pair = 0U;
		for (int j = 1; j >= 0; --j) {
			const int source = low + j;
			const ca::u64 bit = source >= 0 && source < 64 * n ? a._limbs[source / 64] >> (source % 64) & 1U : 0U;
			pair = pair << 1U | bit;
		}
		shift_left_two(rest, w, pair);
		for (int i = 0; i < w; ++i)
			trial[i] = root[i];
		shift_left_two(trial, w, 1U);
		shift_left_one(root, w, 0U);
		if (compare_limbs(rest, trial, w) >= 0) {
			sub_limbs(rest, trial, w);
			root[0] |= 1U;
		}
	}
	const ca::i64 scale = (t - s) / 2;
	bool exact = true;
	for (int i = 0; i < w; ++i)
		exact = exact && rest[i] == 0U;
	if (!exact)
		error = radius_add(error, radius_pow2(scale));
	return pack(root, w, scale, false, n, error);
}

/* x at n limbs, widened to n + 1. */
static auto extend(const ca::math::impl::real& x, const int n) noexcept -> ca::math::impl::real {

	ca::math::impl::real out = x;
	for (int i = n; i > 0; --i)
		out._limbs[i] = x._limbs[i - 1];
	out._limbs[0] = 0U;
	return out;
}

static auto real_of_radius(const ca::math::impl::radius r, const bool negative, const int n) noexcept -> ca::math::impl::real {

	ca::math::impl::real out{};
	if (r._m == 0U)
		return out;
	const int z = ca::countl_zero(r._m);
	out._limbs[n - 1] = r._m << z;
	    out._exponent = r._e + 64 - z;
	    out._negative = negative;
	return out;
}


// -- ROUNDING ---------------------------------------------------------------

static auto overflow(const bool negative, const ca::math::impl::format f, const ca::math::impl::rounding mode) noexcept -> ca::math::impl::rounded {

	const bool infinite = mode == ca::math::impl::rounding::nearest
	                   || (mode == ca::math::impl::rounding::up && !negative)
	                   || (mode == ca::math::impl::rounding::down && negative);
	if (infinite)
		return {0U, 0, negative, true, true, true};
	const ca::u64 largest = f._precision == 64 ? ~ca::u64{0} : (ca::u64{1} << f._precision) - 1U;
	return {largest, f._max_exponent - f._precision + 1, negative, false, true, true};
}

static auto round_real(const ca::math::impl::real& x, const int n, const ca::math::impl::format f, const ca::math::impl::rounding mode) noexcept -> ca::math::impl::rounded {

	if (is_zero_real(x, n))
		return {0U, 0, x._negative, false, false, false};
	const ca::i64 e = x._exponent - 1;
	if (e > f._max_exponent)
		return overflow(x._negative, f, mode);
	const ca::i64 keep = e >= f._min_exponent ? f._precision : f._precision - (f._min_exponent - e);
	const ca::i64 top = ca::i64{64} * n;
	ca::u64 q = 0U;
	bool half = false;
	bool sticky = false;
	if (keep >= 1) {
		q = bits_at(x._limbs, n, top - keep);
		if (keep < 64)
			q &= (ca::u64{1} << keep) - 1U;
		  half = (bits_at(x._limbs, n, top - keep - 1) & 1U) != 0U;
		sticky = any_below(x._limbs, n, top - keep - 1);
	} else if (keep == 0) {
		  half = true;
		sticky = any_below(x._limbs, n, top - 1);
	} else {
		sticky = true;
	}
	ca::i64 scale = e - keep + 1;
	const bool inexact = half || sticky;
	bool increment = false;
	switch (mode) {
		case ca::math::impl::rounding::nearest:
			increment = half && (sticky || (q & 1U) != 0U);
			break;
		case ca::math::impl::rounding::down:
			increment = x._negative && inexact;
			break;
		case ca::math::impl::rounding::up:
			increment = !x._negative && inexact;
			break;
		case ca::math::impl::rounding::zero:
			break;
	}
	if (increment) {
		if (q == ~ca::u64{0}) {
			q = ca::u64{1} << 63U;
			++scale;
		} else {
			++q;
		}
	}
	if (q == 0U)
		return {0U, 0, x._negative, false, inexact, false};
	const int width = 64 - ca::countl_zero(q);
	if (width > f._precision) {
		q >>= 1U;
		++scale;
	}
	if (scale + (64 - ca::countl_zero(q)) - 1 > f._max_exponent)
		return overflow(x._negative, f, mode);
	return {q, scale, x._negative, false, inexact, false};
}

static auto same(const ca::math::impl::rounded& a, const ca::math::impl::rounded& b) noexcept -> bool {
	return a._significand == b._significand && a._exponent == b._exponent && a._negative == b._negative && a._infinite == b._infinite;
}


// -- BALL -------------------------------------------------------------------

static auto invalid(void) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out{};
	out._valid = false;
	return out;
}

auto ca::math::impl::zero(void) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out{};
	out._valid = true;
	return out;
}

auto ca::math::impl::exact(const ca::u64 significand, const ca::i64 exponent, const bool negative, const int n) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out = ca::math::impl::zero();
	if (significand == 0U)
		return out;
	const int z = ca::countl_zero(significand);
	out._mid._limbs[n - 1] = significand << z;
	    out._mid._exponent = exponent + 64 - z;
	    out._mid._negative = negative;
	return out;
}

auto ca::math::impl::integer(const ca::u64 value, const int n) noexcept -> ca::math::impl::ball {
	return ca::math::impl::exact(value, 0, false, n);
}

auto ca::math::impl::constant(const ca::u64* const limbs, const int exponent, const int n) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out = ca::math::impl::zero();
	for (int i = 0; i < n; ++i)
		out._mid._limbs[n - 1 - i] = limbs[i];
	out._mid._exponent = exponent;
	          out._rad = {2U, exponent - ca::i64{64} * n};
	return out;
}

auto ca::math::impl::pi(const int n) noexcept -> ca::math::impl::ball {
	return ca::math::impl::constant(ca::math::impl::PI, ca::math::impl::PI_EXPONENT, n);
}

auto ca::math::impl::ln2(const int n) noexcept -> ca::math::impl::ball {
	return ca::math::impl::constant(ca::math::impl::LN2, ca::math::impl::LN2_EXPONENT, n);
}

auto ca::math::impl::ln10(const int n) noexcept -> ca::math::impl::ball {
	return ca::math::impl::constant(ca::math::impl::LN10, ca::math::impl::LN10_EXPONENT, n);
}

auto ca::math::impl::ln_sqrt_2pi(const int n) noexcept -> ca::math::impl::ball {
	return ca::math::impl::constant(ca::math::impl::LN_SQRT_2PI, ca::math::impl::LN_SQRT_2PI_EXPONENT, n);
}

auto ca::math::impl::two_over_sqrt_pi(const int n) noexcept -> ca::math::impl::ball {
	return ca::math::impl::constant(ca::math::impl::TWO_OVER_SQRT_PI, ca::math::impl::TWO_OVER_SQRT_PI_EXPONENT, n);
}

auto ca::math::impl::stirling(const int k, const int n) noexcept -> ca::math::impl::ball {

	const ca::math::impl::ball c = ca::math::impl::constant(ca::math::impl::STIRLING[k - 1], ca::math::impl::STIRLING_EXPONENT[k - 1], n);
	return (k & 1) != 0 ? c : ca::math::impl::neg(c);
}

auto ca::math::impl::narrow(const ca::math::impl::ball& x, const int from, const int to) noexcept -> ca::math::impl::ball {

	if (from == to)
		return x;
	ca::math::impl::ball out = x;
	out._mid = pack(x._mid._limbs, from, x._mid._exponent - ca::i64{64} * from, x._mid._negative, to, out._rad);
	return out;
}

auto ca::math::impl::is_zero(const ca::math::impl::ball& x, const int n) noexcept -> bool {
	return is_zero_real(x._mid, n) && x._rad._m == 0U;
}

auto ca::math::impl::is_signed(const ca::math::impl::ball& x, const int n) noexcept -> bool {
	return !is_zero_real(x._mid, n) && radius_sub_down(radius_lower(x._mid, n), x._rad)._m != 0U;
}

auto ca::math::impl::magnitude(const ca::math::impl::ball& x, const int n) noexcept -> ca::i64 {

	constexpr ca::i64 NONE = -(ca::i64{1} << 60);
	const ca::i64 from_mid = is_zero_real(x._mid, n) ? NONE : x._mid._exponent;
	const ca::i64 from_rad = x._rad._m == 0U ? NONE : x._rad._e + 32;
	return (from_mid > from_rad ? from_mid : from_rad) + 1;
}

auto ca::math::impl::exponent(const ca::math::impl::ball& x) noexcept -> ca::i64 {
	return x._mid._exponent;
}

auto ca::math::impl::add(const ca::math::impl::ball& a, const ca::math::impl::ball& b, const int n) noexcept -> ca::math::impl::ball {

	if (!a._valid || !b._valid)
		return invalid();
	ca::math::impl::ball out = ca::math::impl::zero();
	out._rad = radius_add(a._rad, b._rad);
	out._mid = real_add(a._mid, b._mid, n, out._rad);
	return out;
}

auto ca::math::impl::sub(const ca::math::impl::ball& a, const ca::math::impl::ball& b, const int n) noexcept -> ca::math::impl::ball {
	return ca::math::impl::add(a, ca::math::impl::neg(b), n);
}

auto ca::math::impl::mul(const ca::math::impl::ball& a, const ca::math::impl::ball& b, const int n) noexcept -> ca::math::impl::ball {

	if (!a._valid || !b._valid)
		return invalid();
	ca::math::impl::ball out = ca::math::impl::zero();
	out._rad = radius_add(radius_add(radius_mul(radius_upper(a._mid, n), b._rad), radius_mul(radius_upper(b._mid, n), a._rad)), radius_mul(a._rad, b._rad));
	out._mid = real_mul(a._mid, b._mid, n, out._rad);
	return out;
}

auto ca::math::impl::div(const ca::math::impl::ball& a, const ca::math::impl::ball& b, const int n) noexcept -> ca::math::impl::ball {

	if (!a._valid || !b._valid || is_zero_real(b._mid, n))
		return invalid();
	const ca::math::impl::radius low = radius_sub_down(radius_lower(b._mid, n), b._rad);
	if (low._m == 0U)
		return invalid();
	ca::math::impl::ball out = ca::math::impl::zero();
	ca::math::impl::radius truncation{0U, 0};
	out._mid = real_div(a._mid, b._mid, n, truncation);
	const ca::math::impl::radius quotient = radius_add(radius_upper(out._mid, n), truncation);
	out._rad = radius_add(radius_div_up(radius_add(a._rad, radius_mul(quotient, b._rad)), low), truncation);
	return out;
}

auto ca::math::impl::sqrt(const ca::math::impl::ball& a, const int n) noexcept -> ca::math::impl::ball {

	if (!a._valid)
		return invalid();
	if (is_zero_real(a._mid, n))
		return a._rad._m == 0U ? a : invalid();
	if (a._mid._negative || radius_sub_down(radius_lower(a._mid, n), a._rad)._m == 0U)
		return invalid();
	ca::math::impl::ball out = ca::math::impl::zero();
	ca::math::impl::radius truncation{0U, 0};
	out._mid = real_sqrt(a._mid, n, truncation);
	out._rad = radius_add(radius_div_up(a._rad, radius_lower(out._mid, n)), truncation);
	return out;
}

auto ca::math::impl::mul_integer(const ca::math::impl::ball& a, const ca::u64 k, const int n) noexcept -> ca::math::impl::ball {

	if (!a._valid)
		return invalid();
	ca::math::impl::ball out = ca::math::impl::zero();
	out._rad = radius_mul(a._rad, radius_up(k, 0));
	out._mid = real_mul_integer(a._mid, k, n, out._rad);
	return out;
}

auto ca::math::impl::div_integer(const ca::math::impl::ball& a, const ca::u64 k, const int n) noexcept -> ca::math::impl::ball {

	if (!a._valid || k == 0U)
		return invalid();
	ca::math::impl::ball out = ca::math::impl::zero();
	out._rad = radius_div_up(a._rad, radius_down(k, 0));
	out._mid = real_div_integer(a._mid, k, n, out._rad);
	return out;
}

auto ca::math::impl::neg(const ca::math::impl::ball& a) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out = a;
	out._mid._negative = !a._mid._negative;
	return out;
}

auto ca::math::impl::abs(const ca::math::impl::ball& a) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out = a;
	out._mid._negative = false;
	return out;
}

auto ca::math::impl::ldexp(const ca::math::impl::ball& a, const ca::i64 k) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out = a;
	out._mid._exponent += k;
	if (out._rad._m != 0U)
		out._rad._e += k;
	return out;
}

auto ca::math::impl::widen(const ca::math::impl::ball& a, const ca::i64 e) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out = a;
	out._rad = radius_add(a._rad, radius_pow2(e));
	return out;
}

auto ca::math::impl::from_limbs(const ca::u64* const buffer, const int w, const ca::i64 scale, const bool negative, const int n) noexcept -> ca::math::impl::ball {

	ca::math::impl::ball out = ca::math::impl::zero();
	out._mid = pack(buffer, w, scale, negative, n, out._rad);
	return out;
}

auto ca::math::impl::compare(const ca::math::impl::ball& a, const ca::math::impl::ball& b, const int n) noexcept -> int {

	const bool az = is_zero_real(a._mid, n);
	const bool bz = is_zero_real(b._mid, n);
	if (az && bz)
		return 0;
	const int sa = az ? 0 : (a._mid._negative ? -1 : 1);
	const int sb = bz ? 0 : (b._mid._negative ? -1 : 1);
	if (sa != sb)
		return sa < sb ? -1 : 1;
	int magnitude = 0;
	if (a._mid._exponent != b._mid._exponent)
		magnitude = a._mid._exponent < b._mid._exponent ? -1 : 1;
	else
		magnitude = compare_limbs(a._mid._limbs, b._mid._limbs, n);
	return sa < 0 ? -magnitude : magnitude;
}

auto ca::math::impl::exact_value(const ca::math::impl::ball& a, const int n, ca::u64& odd, ca::i64& e) noexcept -> bool {

	if (!a._valid || a._rad._m != 0U || is_zero_real(a._mid, n))
		return false;
	int low = 0;
	while (a._mid._limbs[low] == 0U)
		++low;
	const int trailing = ca::countr_zero(a._mid._limbs[low]);
	const ca::i64 lowest = ca::i64{64} * low + trailing;
	const ca::i64 top = ca::i64{64} * n;
	if (top - lowest > 64)
		return false;
	odd = bits_at(a._mid._limbs, n, lowest);
	  e = a._mid._exponent - top + lowest;
	return true;
}

auto ca::math::impl::nudge(const ca::math::impl::ball& v, const bool up, const int n) noexcept -> ca::math::impl::ball {

	const ca::math::impl::ball hair = ca::math::impl::exact(1U, v._mid._exponent - ca::i64{64} * n, !up, n);
	return ca::math::impl::add(v, hair, n);
}

auto ca::math::impl::nearest_integer(const ca::math::impl::ball& a, const int n, ca::i64& out) noexcept -> bool {

	if (is_zero_real(a._mid, n)) {
		out = 0;
		return true;
	}
	const ca::i64 e = a._mid._exponent;
	if (e > 62)
		return false;
	ca::u64 value = 0U;
	if (e == 0)
		value = 1U;
	else if (e > 0) {
		const ca::u64 top = a._mid._limbs[n - 1];
		value = top >> (64 - e);
		value += top >> (63 - e) & 1U;
	}
	out = a._mid._negative ? -static_cast<ca::i64>(value) : static_cast<ca::i64>(value);
	return true;
}

auto ca::math::impl::round(const ca::math::impl::ball& x, const int n, const ca::math::impl::format f, const ca::math::impl::rounding mode, ca::math::impl::rounded& out) noexcept -> bool {

	if (!x._valid)
		return false;
	if (x._rad._m == 0U) {
		out = round_real(x._mid, n, f, mode);
		return true;
	}
	ca::math::impl::radius r = x._rad;
	if (!is_zero_real(x._mid, n))
		r = radius_add(r, radius_pow2(x._mid._exponent - ca::i64{64} * n - 32));
	r = radius_mul(r, radius_up(2U, 0));
	const ca::math::impl::real mid = extend(x._mid, n);
	ca::math::impl::radius ignored{0U, 0};
	const ca::math::impl::real low = real_add(mid, real_of_radius(r, true, n + 1), n + 1, ignored);
	const ca::math::impl::real high = real_add(mid, real_of_radius(r, false, n + 1), n + 1, ignored);
	const ca::math::impl::rounded a = round_real(low, n + 1, f, mode);
	const ca::math::impl::rounded b = round_real(high, n + 1, f, mode);
	if (!same(a, b))
		return false;
	         out = a;
	out._inexact = true;
	return true;
}

auto ca::math::impl::round_midpoint(const ca::math::impl::ball& x, const int n, const ca::math::impl::format f, const ca::math::impl::rounding mode) noexcept -> ca::math::impl::rounded {

	ca::math::impl::rounded out = round_real(x._mid, n, f, mode);
	out._inexact = true;
	return out;
}

#if ca_compiler(clang)
#	pragma clang attribute pop
#endif
