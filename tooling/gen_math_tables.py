#!/usr/bin/env python3
"""Generate lib/1-primitives/math/impl/math_tables.hpp: the constants of the correctly rounded math.

Usage: gen_math_tables.py [lib] [--clean | --fclean]   (default: <repo>/src/lib)

Each constant is computed exactly enough with Python integers, then checked against a second,
independent formula:
  PI       pi = 16 atan(1/5) - 4 atan(1/239)            check: 48 atan(1/18) + 32 atan(1/57) - 20 atan(1/239)
  LN2      2 atanh(1/3)                                  check: 18 atanh(1/26) - 2 atanh(1/4801) + 8 atanh(1/8749)
  LN10     3 ln2 + 2 atanh(1/9)                          check: 10 = 2^3 1.25 through the check ln2 and 2 atanh(1/19) twice
  TWO_OVER_PI  the bits of 2 / pi from 2^-1 down, enough for the reduction of the largest long double
Each is a significand of CONSTANT_LIMBS 64-bit limbs, most significant first, the top bit set,
and an exponent e: value = 0.limbs 2^e. The limbs are truncated; the error is below one unit of
the last limb.

quick_tables.hpp holds the double-doubles of the fast tier: pi, ln 2, ln 10, pi / 2 in three
parts, 2^(j/64), the logs of the inverses near 1 + j/64, atan, sin and cos of j/64, and the
series coefficients. Each is computed at 384 bits, checked by an identity (2^(j/64)^64 = 2^j,
e^-log = the inverse, tan atan = the argument, sin^2 + cos^2 = 1 and the double angle), and
rounded to hi + lo within 2^-105 |hi|. Never edit the headers.
"""

import argparse
import math
import os
import sys
from fractions import Fraction

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cleanup  # noqa: E402

AP = argparse.ArgumentParser(description=__doc__.split('\n')[0])
AP.add_argument('lib', nargs='?', default=os.path.join(cleanup.REPO, 'src', 'lib'))
cleanup.add_arguments(AP)
OPTS = AP.parse_args()
OUT = os.path.join(OPTS.lib, '1-primitives', 'math', 'impl', 'math_tables.hpp')
QUICK_OUT = os.path.join(OPTS.lib, '1-primitives', 'math', 'impl', 'quick_tables.hpp')

if OPTS.clean or OPTS.fclean:
	sys.exit(cleanup.run(OPTS, 'gen_math_tables', cleanup.bytecode(), [OUT, QUICK_OUT]))

CONSTANT_LIMBS = 36
TWO_OVER_PI_LIMBS = 300
GUARD = 128
MASK = (1 << 64) - 1


def atan_inv(n, bits):
	one = 1 << bits
	total, term, k, sign = 0, one // n, 1, 1
	while term:
		total += sign * (term // k)
		term //= n * n
		k += 2
		sign = -sign
	return total


def atanh_inv(n, bits):
	one = 1 << bits
	total, term, k = 0, one // n, 1
	while term:
		total += term // k
		term //= n * n
		k += 2
	return total


def pi_fixed(bits):
	b = bits + GUARD
	value = 16 * atan_inv(5, b) - 4 * atan_inv(239, b)
	check = 48 * atan_inv(18, b) + 32 * atan_inv(57, b) - 20 * atan_inv(239, b)
	assert abs(value - check) < 1 << 16
	return value >> GUARD


def ln2_fixed(bits):
	b = bits + GUARD
	value = 2 * atanh_inv(3, b)
	check = 18 * atanh_inv(26, b) - 2 * atanh_inv(4801, b) + 8 * atanh_inv(8749, b)
	assert abs(value - check) < 1 << 16
	return value >> GUARD


def ln10_fixed(bits):
	b = bits + GUARD
	value = 3 * 2 * atanh_inv(3, b) + 2 * atanh_inv(9, b)
	ln2 = 18 * atanh_inv(26, b) - 2 * atanh_inv(4801, b) + 8 * atanh_inv(8749, b)
	ln5_4 = 2 * atanh_inv(9, b)
	ln10_9 = 2 * atanh_inv(19, b)
	ln9_8 = 2 * atanh_inv(17, b)
	check = 3 * ln2 + ln9_8 + ln10_9
	assert abs(value - check) < 1 << 16 and abs(ln5_4 - ln9_8 - ln10_9) < 1 << 16
	return value >> GUARD


def significand(fixed, bits, limbs):
	exponent = fixed.bit_length() - bits
	width = 64 * limbs
	shift = fixed.bit_length() - width
	mantissa = fixed >> shift
	assert mantissa.bit_length() == width
	return [(mantissa >> (64 * (limbs - 1 - i))) & MASK for i in range(limbs)], exponent


WIDTH = 64 * CONSTANT_LIMBS + 64
pi = pi_fixed(WIDTH)
ln2 = ln2_fixed(WIDTH)
ln10 = ln10_fixed(WIDTH)


def log_fixed(v, bits):
	"""ln of v (fixed point, bits fractional bits) by 2 atanh((v - 1) / (v + 1))."""
	one = 1 << bits
	z = ((v - one) << bits) // (v + one)
	sign = -1 if z < 0 else 1
	z = abs(z)
	z2 = (z * z) >> bits
	total, term, k = 0, z, 1
	while term:
		total += term // k
		term = (term * z2) >> bits
		k += 2
	return sign * 2 * total


def ln_sqrt_2pi_fixed(bits):
	b = bits + GUARD
	p = pi_fixed(b)
	l2 = ln2_fixed(b)
	value = 3 * l2 + log_fixed(p >> 2, b)
	check = 2 * l2 + log_fixed(p >> 1, b)
	assert abs(value - check) < 1 << 16
	return value >> (GUARD + 1)


def two_over_sqrt_pi_fixed(bits):
	b = bits + GUARD
	p = pi_fixed(b)
	root = math.isqrt(p << b)
	value = (2 << (2 * b)) // root
	assert abs(((value * value >> b) * p >> b) - (4 << b)) < 1 << 24
	return value >> GUARD


ln_sqrt_2pi = ln_sqrt_2pi_fixed(WIDTH)
two_over_sqrt_pi = two_over_sqrt_pi_fixed(WIDTH)
constants = [
	('PI', 'pi', *significand(pi, WIDTH, CONSTANT_LIMBS)),
	('LN2', 'ln 2', *significand(ln2, WIDTH, CONSTANT_LIMBS)),
	('LN10', 'ln 10', *significand(ln10, WIDTH, CONSTANT_LIMBS)),
	('LN_SQRT_2PI', 'ln sqrt(2 pi)', *significand(ln_sqrt_2pi, WIDTH, CONSTANT_LIMBS)),
	('TWO_OVER_SQRT_PI', '2 / sqrt(pi)', *significand(two_over_sqrt_pi, WIDTH, CONSTANT_LIMBS)),
]

STIRLING_COUNT = 128
STIRLING_LIMBS = 33
bernoulli = [Fraction(1)]
for m in range(1, 2 * STIRLING_COUNT + 1):
	bernoulli.append(-sum(math.comb(m + 1, k) * bernoulli[k] for k in range(m)) / (m + 1))
assert bernoulli[1] == Fraction(-1, 2) and bernoulli[2] == Fraction(1, 6) and bernoulli[12] == Fraction(-691, 2730)
stirling = [bernoulli[2 * k] / (2 * k * (2 * k - 1)) for k in range(1, STIRLING_COUNT + 1)]
assert all((c > 0) == (k % 2 == 0) for k, c in enumerate(stirling))


def fraction_significand(fr, limbs):
	"""|fr| = 0.limbs 2^e, limbs truncated, the top bit set."""
	fr = abs(fr)
	e = fr.numerator.bit_length() - fr.denominator.bit_length()
	while fr >= Fraction(2) ** e:
		e += 1
	while fr < Fraction(2) ** (e - 1):
		e -= 1
	width = 64 * limbs
	mantissa = math.floor(fr * Fraction(2) ** (width - e))
	assert mantissa.bit_length() == width
	return [(mantissa >> (64 * (limbs - 1 - i))) & MASK for i in range(limbs)], e


stirling_parts = [fraction_significand(c, STIRLING_LIMBS) for c in stirling]

FRACTION = 64 * TWO_OVER_PI_LIMBS
pi_wide = pi_fixed(FRACTION + 64)
two_over_pi = (1 << (2 * FRACTION + 64 + 1)) // pi_wide
assert two_over_pi.bit_length() == FRACTION
two_over_pi_limbs = [(two_over_pi >> (64 * (TWO_OVER_PI_LIMBS - 1 - i))) & MASK for i in range(TWO_OVER_PI_LIMBS)]
assert two_over_pi_limbs[0] >> 60 == 0xA


def rows(limbs):
	out = []
	for i in range(0, len(limbs), 4):
		out.append('\t\t\t' + ' '.join(f'0x{v:016X}U,' for v in limbs[i:i + 4]))
	return '\n'.join(out)


def rows_int(values):
	out = []
	for i in range(0, len(values), 16):
		out.append('\t\t\t' + ' '.join(f'{v},' for v in values[i:i + 16]))
	return '\n'.join(out)


blocks = []
for name, what, limbs, exponent in constants:
	blocks.append(f"""		/* @DOC {what} = 0.{name} 2^{name}_EXPONENT, truncated to {CONSTANT_LIMBS} limbs. */
		inline constexpr ca::u64 {name}[{CONSTANT_LIMBS}] = {{
{rows(limbs)}
		}};

		/* @DOC The exponent of {name}. */
		inline constexpr int {name}_EXPONENT = {exponent};
""")

TEXT = f"""#ifndef ca_primitives_math_impl_math_tables_hpp
#define ca_primitives_math_impl_math_tables_hpp

#include "1-primitives/integers/u64.hpp"

// Generated by tooling/gen_math_tables.py. Do not edit.


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {{


	// -- MATH TABLES --------------------------------------------------------

	namespace math::impl {{

		/* @DOC Limbs of each constant but 2 / pi. */
		inline constexpr int CONSTANT_LIMBS = {CONSTANT_LIMBS};

{chr(10).join(blocks)}
		/* @DOC Limbs of 2 / pi. */
		inline constexpr int TWO_OVER_PI_LIMBS = {TWO_OVER_PI_LIMBS};

		/* @DOC The bits of 2 / pi after the binary point, 2^-1 first, truncated. */
		inline constexpr ca::u64 TWO_OVER_PI[{TWO_OVER_PI_LIMBS}] = {{
{rows(two_over_pi_limbs)}
		}};

		/* @DOC The coefficients of Stirling's series, and the limbs of each. */
		inline constexpr int STIRLING_COUNT = {STIRLING_COUNT};
		inline constexpr int STIRLING_LIMBS = {STIRLING_LIMBS};

		/* @DOC |B_2k / (2k (2k - 1))| = 0.STIRLING[k - 1] 2^STIRLING_EXPONENT[k - 1], truncated;
		   positive for odd k, negative for even k. */
		inline constexpr ca::u64 STIRLING[{STIRLING_COUNT}][{STIRLING_LIMBS}] = {{
{chr(10).join('			{' + chr(10) + rows(limbs).replace(chr(9) * 3, chr(9) * 4) + chr(10) + '			},' for limbs, _ in stirling_parts)}
		}};

		/* @DOC The exponents of STIRLING. */
		inline constexpr int STIRLING_EXPONENT[{STIRLING_COUNT}] = {{
{rows_int([e for _, e in stirling_parts])}
		}};

	}} // namespace math::impl

}} // namespace ca

#endif // ca_primitives_math_impl_math_tables_hpp
"""

QB = 384
QONE = 1 << QB


def q_fix(fr):
	return (fr.numerator << QB) // fr.denominator


def q_mul(a, b):
	return (a * b) >> QB


def q_exp(xf):
	s = 24
	y = xf >> s
	total, term, k = QONE, QONE, 1
	while term:
		term = q_mul(term, y) // k
		total += term
		k += 1
	for _ in range(s):
		total = q_mul(total, total)
	return total


def q_log(fr):
	ratio = (fr - 1) / (fr + 1)
	z = q_fix(abs(ratio))
	z2 = q_mul(z, z)
	total, term, k = 0, z, 1
	while term:
		total += term // k
		term = q_mul(term, z2)
		k += 2
	return 2 * total if ratio >= 0 else -2 * total


def q_sincos(xf):
	x2 = q_mul(xf, xf)
	sine, term, k = 0, xf, 1
	while term:
		sine += term
		term = -q_mul(term, x2) // ((k + 1) * (k + 2))
		k += 2
	cosine, term, k = 0, QONE, 0
	while term:
		cosine += term
		term = -q_mul(term, x2) // ((k + 1) * (k + 2))
		k += 2
	return sine, cosine


def q_atan(xf):
	halvings = 3
	for _ in range(halvings):
		root = math.isqrt((QONE + q_mul(xf, xf)) << QB)
		xf = (xf << QB) // (QONE + root)
	x2 = q_mul(xf, xf)
	total, term, k, sign = 0, xf, 1, 1
	while term:
		total += sign * (term // k)
		term = q_mul(term, x2)
		k += 2
		sign = -sign
	return total << halvings


def near(a, b, ulps=1 << 64):
	return abs(a - b) < ulps


def dd(value):
	"""value (fixed point or Fraction) as hi + lo, the error checked below 2^-105 |hi|."""
	fr = value if isinstance(value, Fraction) else Fraction(value, QONE)
	hi = float(fr)
	lo = float(fr - Fraction(hi))
	assert abs(fr - Fraction(hi) - Fraction(lo)) <= abs(Fraction(hi)) / (1 << 105) or fr == 0
	return hi, lo


def truncated(fr, bits):
	"""fr > 0 truncated to its first bits significant bits."""
	e = fr.numerator.bit_length() - fr.denominator.bit_length()
	scale = Fraction(1 << (bits - e)) if bits >= e else Fraction(1, 1 << (e - bits))
	t = Fraction(math.floor(fr * scale)) / scale
	if t.numerator.bit_length() > bits:
		scale /= 2
		t = Fraction(math.floor(fr * scale)) / scale
	assert t.numerator.bit_length() <= bits and 0 <= fr - t
	return t


pi_q = Fraction(pi_fixed(QB), QONE)
ln2_q = Fraction(ln2_fixed(QB), QONE)
ln10_q = Fraction(ln10_fixed(QB), QONE)
pio2 = pi_q / 2
pio2_1 = truncated(pio2, 33)
pio2_2 = truncated(pio2 - pio2_1, 33)
pio2_3 = pio2 - pio2_1 - pio2_2
assert float(pio2_1) == pio2_1 and float(pio2_2) == pio2_2 and pio2_3 < Fraction(1, 1 << 60)

exp2_table = []
for j in range(64):
	v = q_exp(q_fix(ln2_q * j / 64))
	assert near(v ** 64 >> (63 * QB), QONE << j, 1 << (64 + j))
	exp2_table.append(dd(v))

LOG_LOW, LOG_HIGH = -19, 27
log_inv, log_table = [], []
for j in range(LOG_LOW, LOG_HIGH + 1):
	inv = float(Fraction(64, 64 + j))
	v = -q_log(Fraction(inv))
	assert near(q_exp(v), q_fix(1 / Fraction(inv)))
	log_inv.append(inv)
	log_table.append(dd(v))

atan_table = []
for j in range(65):
	v = q_atan(q_fix(Fraction(j, 64)))
	s, c = q_sincos(v)
	assert near((s << QB) // c if c else 0, q_fix(Fraction(j, 64)))
	atan_table.append(dd(v))

sin_table, cos_table = [], []
for j in range(52):
	s, c = q_sincos(q_fix(Fraction(j, 64)))
	sh, ch = q_sincos(q_fix(Fraction(j, 128)))
	assert near(q_mul(s, s) + q_mul(c, c), QONE) and near(s, 2 * q_mul(sh, ch))
	sin_table.append(dd(s))
	cos_table.append(dd(c))

exp_coeff = [dd(Fraction(1, math.factorial(k))) for k in range(16)]
sin_coeff = [dd(Fraction((-1) ** k, math.factorial(2 * k + 1))) for k in range(14)]
cos_coeff = [dd(Fraction((-1) ** k, math.factorial(2 * k))) for k in range(14)]
atan_coeff = [dd(Fraction((-1) ** k, 2 * k + 1)) for k in range(16)]
atanh_coeff = [dd(Fraction(1, 2 * k + 1)) for k in range(16)]


def f(v):
	return float.hex(v) if v != 0 else '0.0'


def pair(v):
	return f'{{{f(v[0])}, {f(v[1])}}}'


def pairs(name, what, values):
	body = '\n'.join(f'\t\t\t{pair(v)},' for v in values)
	return f"""		/* @DOC {what} */
		inline constexpr ca::f64 {name}[{len(values)}][2] = {{
{body}
		}};
"""


def scalars(name, what, values):
	body = '\n'.join(f'\t\t\t{f(v)},' for v in values)
	return f"""		/* @DOC {what} */
		inline constexpr ca::f64 {name}[{len(values)}] = {{
{body}
		}};
"""


QUICK_TEXT = f"""#ifndef ca_primitives_math_impl_quick_tables_hpp
#define ca_primitives_math_impl_quick_tables_hpp

#include "1-primitives/floats/f64.hpp"

// Generated by tooling/gen_math_tables.py. Do not edit.


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {{


	// -- QUICK TABLES -------------------------------------------------------

	namespace math::impl {{

		/* @DOC Double-doubles {{hi, lo}}, each within 2^-105 |hi| of the exact value. */
		inline constexpr ca::f64 QUICK_PI[2] = {pair(dd(pi_q))};
		inline constexpr ca::f64 QUICK_LN2[2] = {pair(dd(ln2_q))};
		inline constexpr ca::f64 QUICK_LN10[2] = {pair(dd(ln10_q))};
		inline constexpr ca::f64 QUICK_LN2_64[2] = {pair(dd(ln2_q / 64))};
		inline constexpr ca::f64 QUICK_LN_SQRT_2PI[2] = {pair(dd(Fraction(ln_sqrt_2pi, 1 << WIDTH)))};
		inline constexpr ca::f64 QUICK_TWO_OVER_SQRT_PI[2] = {pair(dd(Fraction(two_over_sqrt_pi, 1 << WIDTH)))};

		/* @DOC 64 / ln 2, rounded: picks the reduction, its error is never trusted. */
		inline constexpr ca::f64 QUICK_INV_LN2_64 = {f(float(64 / ln2_q))};

		/* @DOC pi / 2 = PIO2_1 + PIO2_2 + PIO2_3, the first two of 33 bits: k PIO2_1 and
		   k PIO2_2 are exact for k below 2^20. */
		inline constexpr ca::f64 QUICK_PIO2_1 = {f(float(pio2_1))};
		inline constexpr ca::f64 QUICK_PIO2_2 = {f(float(pio2_2))};
		inline constexpr ca::f64 QUICK_PIO2_3[2] = {pair(dd(pio2_3))};

{pairs('QUICK_EXP2', '2^(j / 64).', exp2_table)}
		/* @DOC The least j of the log tables: j indexes m near 1 + j / 64. */
		inline constexpr int QUICK_LOG_LOW = {LOG_LOW};

{scalars('QUICK_LOG_INV', '64 / (64 + j), rounded to a double.', log_inv)}
{pairs('QUICK_LOG', '-ln QUICK_LOG_INV[j], exact for the rounded inverse.', log_table)}
{pairs('QUICK_ATAN', 'atan(j / 64).', atan_table)}
{pairs('QUICK_SIN', 'sin(j / 64).', sin_table)}
{pairs('QUICK_COS', 'cos(j / 64).', cos_table)}
{pairs('QUICK_EXP_COEFF', '1 / k!.', exp_coeff)}
{pairs('QUICK_SIN_COEFF', '(-1)^k / (2k + 1)!.', sin_coeff)}
{pairs('QUICK_COS_COEFF', '(-1)^k / (2k)!.', cos_coeff)}
{pairs('QUICK_ATAN_COEFF', '(-1)^k / (2k + 1).', atan_coeff)}
{pairs('QUICK_ATANH_COEFF', '1 / (2k + 1).', atanh_coeff)}
{pairs('QUICK_STIRLING', 'B_2k / (2k (2k - 1)) at [k - 1].', [dd(c) for c in stirling[:48]])}
	}} // namespace math::impl

}} // namespace ca

#endif // ca_primitives_math_impl_quick_tables_hpp
"""

os.makedirs(os.path.dirname(OUT), exist_ok=True)
for path, text in ((OUT, TEXT), (QUICK_OUT, QUICK_TEXT)):
	old = open(path).read() if os.path.exists(path) else None
	if old != text:
		with open(path, 'w') as f_out:
			f_out.write(text)
		print(f'gen_math_tables: wrote {os.path.relpath(path, cleanup.REPO)}')
	else:
		print(f'gen_math_tables: {os.path.basename(path)} up to date')
