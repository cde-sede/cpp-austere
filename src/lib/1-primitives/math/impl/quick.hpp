/* @DOC The fast tier of the correctly rounded math: a quick ball, its midpoint a double-double
   hi + lo and its radius a double. Every operation adds to the radius its operands' radii as
   they propagate, and a bound of its own rounding error several times the published one of
   its double-double algorithm (3 u^2 for a sum, 7 u^2 for a product, u = 2^-53), and 2^-1060
   for what an underflow may lose; radii are computed to nearest and enlarged by 1 + 2^-45. The
   exact value is always inside. ziv evaluates a function on quick balls first (to nearest:
   MXCSR set for the duration), and on the multiprecision balls of ball.hpp when the quick ball
   cannot decide the rounding, or when an operand or a result leaves the range of doubles.
   x86-64 only; elsewhere ziv starts with the multiprecision balls. */
#ifndef ca_primitives_math_impl_quick_hpp
#define ca_primitives_math_impl_quick_hpp

#include "1-primitives/bit/bit_cast.hpp"
#include "1-primitives/bit/countl_zero.hpp"
#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/compiler.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/math/impl/ball.hpp"

/* Double-double algorithms need each operation rounded on its own: no contraction into fused
   multiply-adds, which would change the error terms. */
#if ca_compiler(gcc)
#	pragma GCC push_options
#	pragma GCC optimize("no-tree-loop-distribute-patterns", "no-stack-protector", "fp-contract=off")
#else
#	pragma clang fp contract(off)
#endif


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- QUICK BALL ---------------------------------------------------------

	namespace math::impl {

		/* @DOC The precision of the fast tier, passed where the multiprecision balls take their
		   limb count. */
		struct fast final {
				using self = ca::math::impl::fast;
		}; // struct fast

		/* @DOC The exact value lies within _rad of _hi + _lo, |_lo| at most half an ulp of _hi;
		   _valid false when an operation could not bound it or left the range of doubles. */
		struct quick final {
				using self = ca::math::impl::quick;
				ca::f64 _hi;
				ca::f64 _lo;
				ca::f64 _rad;
				bool _valid;
		}; // struct quick

		/* @DOC The ball of a precision: ball for a limb count, quick for fast. */
		template <typename N>
		struct tier final {
				using self = ca::math::impl::tier<N>;
				using type = ca::math::impl::ball;
		}; // struct tier

		template <>
		struct tier<ca::math::impl::fast> final {
				using self = ca::math::impl::tier<ca::math::impl::fast>;
				using type = ca::math::impl::quick;
		}; // struct tier

		/* @DOC The ball of precision N. */
		template <typename N>
		using ball_type = typename ca::math::impl::tier<N>::type;

		/* @DOC An exact sum of two doubles, |_lo| at most half an ulp of _hi. */
		struct twin final {
				using self = ca::math::impl::twin;
				ca::f64 _hi;
				ca::f64 _lo;
		}; // struct twin

		/* @DOC Below every rounding error of an operation whose result underflows. */
		inline constexpr ca::f64 QUICK_TINY = 0x1p-1060;

		/* @DOC The factor that makes a radius computed to nearest an upper bound. */
		inline constexpr ca::f64 QUICK_SAFE = 1.0 + 0x1p-45;

		/* @DOC |v|. */
		inline auto absolute(const ca::f64 v) noexcept -> ca::f64 {
			return v < 0.0 ? -v : v;
		}

		/* @DOC 2^k, k from -1074 to 1023. */
		inline auto power_of_two(const int k) noexcept -> ca::f64 {

			if (k >= -1022)
				return ca::bit_cast<ca::f64>(static_cast<ca::u64>(k + 1023) << 52U);
			return ca::bit_cast<ca::f64>(ca::u64{1} << static_cast<unsigned>(k + 1074));
		}

		/* @DOC v rounded to the nearest integer, ties to even. */
		inline auto nearest_double(const ca::f64 v) noexcept -> ca::f64 {

			constexpr ca::f64 SHIFTER = 0x1.8p52;
			if (!(ca::math::impl::absolute(v) < 0x1p52))
				return v;
			return (v + SHIFTER) - SHIFTER;
		}

		/* @DOC a + b exactly (Knuth). */
		inline auto two_sum(const ca::f64 a, const ca::f64 b) noexcept -> ca::math::impl::twin {

			const ca::f64 s = a + b;
			const ca::f64 c = s - a;
			return {s, (a - (s - c)) + (b - c)};
		}

		/* @DOC a + b exactly, |a| at least |b| (Dekker). */
		inline auto fast_two_sum(const ca::f64 a, const ca::f64 b) noexcept -> ca::math::impl::twin {

			const ca::f64 s = a + b;
			return {s, b - (s - a)};
		}

		/* @DOC a b exactly, without overflow (Dekker and Veltkamp, or a fused multiply-add). */
		inline auto two_prod(const ca::f64 a, const ca::f64 b) noexcept -> ca::math::impl::twin {

			const ca::f64 p = a * b;
#if defined(__FMA__)
			return {p, __builtin_fma(a, b, -p)};
#else
			constexpr ca::f64 SPLITTER = 134217729.0;
			const ca::f64 ta = SPLITTER * a;
			const ca::f64 ah = ta - (ta - a);
			const ca::f64 al = a - ah;
			const ca::f64 tb = SPLITTER * b;
			const ca::f64 bh = tb - (tb - b);
			const ca::f64 bl = b - bh;
			return {p, ((ah * bh - p) + ah * bl + al * bh) + al * bl};
#endif
		}

		/* @DOC The square root of v, correctly rounded, v positive. */
		inline auto root_double(const ca::f64 v) noexcept -> ca::f64 {

#if ca_architecture(x86_64)
			ca::f64 r;
			asm("sqrtsd %1, %0" : "=x"(r) : "x"(v));
			return r;
#else
			return __builtin_sqrt(v);
#endif
		}

		/* @DOC A quick ball of value v and radius rad, invalid when any is not finite or v is beyond
		   2^1000. */
		inline auto settle(const ca::math::impl::twin v, const ca::f64 rad, const bool valid) noexcept -> ca::math::impl::quick {

			const bool ok = valid && ca::math::impl::absolute(v._hi) < 0x1p1000 && rad < 0x1p1000;
			return {v._hi, v._lo, rad, ok};
		}

		/* @DOC An invalid quick ball, NaN throughout: a test on it that forgets _valid still fails. */
		inline auto quick_invalid(void) noexcept -> ca::math::impl::quick {

			constexpr ca::f64 NOT_A_NUMBER = __builtin_nan("");
			return {NOT_A_NUMBER, NOT_A_NUMBER, NOT_A_NUMBER, false};
		}

		/* @DOC A table double-double, within 2^-105 |hi| (the generator checks it). */
		inline auto quick_constant(const ca::f64 (&v)[2]) noexcept -> ca::math::impl::quick {
			return {v[0], v[1], ca::math::impl::absolute(v[0]) * 0x1p-104, true};
		}

		/* @DOC A double, exact. */
		inline auto quick_double(const ca::f64 v) noexcept -> ca::math::impl::quick {
			return {v, 0.0, 0.0, true};
		}

		/* @DOC m exactly as hi + lo. */
		inline auto twin_of(const ca::u64 m) noexcept -> ca::math::impl::twin {

			if (m >> 53U == 0U)
				return {static_cast<ca::f64>(m), 0.0};
			const ca::u64 low = m & ((ca::u64{1} << 11U) - 1U);
			return ca::math::impl::fast_two_sum(static_cast<ca::f64>(m - low), static_cast<ca::f64>(low));
		}

		/* @DOC Zero, exact. */
		inline auto zero(ca::math::impl::fast) noexcept -> ca::math::impl::quick {
			return {0.0, 0.0, 0.0, true};
		}

		/* @DOC significand 2^exponent, exact; invalid beyond 2^-960 .. 2^1000. */
		inline auto exact(const ca::u64 significand, const ca::i64 exponent, const bool negative, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

			if (significand == 0U)
				return {0.0, 0.0, 0.0, true};
			const ca::i64 top = exponent + (64 - ca::countl_zero(significand));
			if (top < -960 || top > 1000)
				return ca::math::impl::quick_invalid();
			const ca::math::impl::twin m = ca::math::impl::twin_of(significand);
			const ca::f64 scale = ca::math::impl::power_of_two(static_cast<int>(exponent));
			const ca::f64 hi = m._hi * scale;
			const ca::f64 lo = m._lo * scale;
			return negative ? ca::math::impl::quick{-hi, -lo, 0.0, true} : ca::math::impl::quick{hi, lo, 0.0, true};
		}

		/* @DOC An unsigned integer, exact. */
		inline auto integer(const ca::u64 value, ca::math::impl::fast) noexcept -> ca::math::impl::quick {
			return ca::math::impl::exact(value, 0, false, ca::math::impl::fast{});
		}

		/* @DOC The operations; each result's radius covers its operands' and its own rounding. */
		inline auto add(const ca::math::impl::quick& a, const ca::math::impl::quick& b, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

			const ca::math::impl::twin s = ca::math::impl::two_sum(a._hi, b._hi);
			const ca::math::impl::twin t = ca::math::impl::two_sum(a._lo, b._lo);
			const ca::math::impl::twin v = ca::math::impl::fast_two_sum(s._hi, s._lo + t._hi);
			const ca::math::impl::twin z = ca::math::impl::fast_two_sum(v._hi, t._lo + v._lo);
			const ca::f64 rad = (a._rad + b._rad + ca::math::impl::absolute(z._hi) * 0x1p-102 + ca::math::impl::QUICK_TINY) * ca::math::impl::QUICK_SAFE;
			return ca::math::impl::settle(z, rad, a._valid && b._valid);
		}

		inline auto neg(const ca::math::impl::quick& a) noexcept -> ca::math::impl::quick {
			return {-a._hi, -a._lo, a._rad, a._valid};
		}

		inline auto sub(const ca::math::impl::quick& a, const ca::math::impl::quick& b, ca::math::impl::fast) noexcept -> ca::math::impl::quick {
			return ca::math::impl::add(a, ca::math::impl::neg(b), ca::math::impl::fast{});
		}

		inline auto mul(const ca::math::impl::quick& a, const ca::math::impl::quick& b, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

			const ca::math::impl::twin p = ca::math::impl::two_prod(a._hi, b._hi);
			const ca::math::impl::twin z = ca::math::impl::fast_two_sum(p._hi, p._lo + (a._hi * b._lo + a._lo * b._hi));
			const ca::f64 ma = ca::math::impl::absolute(a._hi) + ca::math::impl::absolute(a._lo);
			const ca::f64 mb = ca::math::impl::absolute(b._hi) + ca::math::impl::absolute(b._lo);
			const ca::f64 rad = (ma * b._rad + mb * a._rad + a._rad * b._rad + ca::math::impl::absolute(z._hi) * 0x1p-100 + ca::math::impl::QUICK_TINY) * ca::math::impl::QUICK_SAFE;
			return ca::math::impl::settle(z, rad, a._valid && b._valid);
		}

		inline auto div(const ca::math::impl::quick& a, const ca::math::impl::quick& b, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

			const ca::f64 bh = ca::math::impl::absolute(b._hi);
			if (!(bh > 0.0) || !(b._rad <= bh * 0x1p-20))
				return ca::math::impl::quick_invalid();
			const ca::f64 q1 = a._hi / b._hi;
			const ca::math::impl::twin p = ca::math::impl::two_prod(q1, b._hi);
			const ca::f64 r = (((a._hi - p._hi) - p._lo) + a._lo) - q1 * b._lo;
			const ca::math::impl::twin z = ca::math::impl::fast_two_sum(q1, r / b._hi);
			const ca::f64 q = ca::math::impl::absolute(z._hi) * (1.0 + 0x1p-40);
			const ca::f64 rad = ((a._rad + q * b._rad) / (bh * (1.0 - 0x1p-19)) + q * 0x1p-97 + ca::math::impl::QUICK_TINY) * ca::math::impl::QUICK_SAFE;
			return ca::math::impl::settle(z, rad, a._valid && b._valid);
		}

		inline auto sqrt(const ca::math::impl::quick& a, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

			if (a._hi == 0.0 && a._rad == 0.0)
				return a;
			if (!(a._hi > 0.0) || !(a._rad <= a._hi * 0x1p-20))
				return ca::math::impl::quick_invalid();
			const ca::f64 s = ca::math::impl::root_double(a._hi);
			const ca::math::impl::twin p = ca::math::impl::two_prod(s, s);
			const ca::math::impl::twin z = ca::math::impl::fast_two_sum(s, (((a._hi - p._hi) - p._lo) + a._lo) / (2.0 * s));
			const ca::f64 rad = (a._rad / (z._hi * (1.0 - 0x1p-40)) + z._hi * 0x1p-100 + ca::math::impl::QUICK_TINY) * ca::math::impl::QUICK_SAFE;
			return ca::math::impl::settle(z, rad, a._valid);
		}

		inline auto mul_integer(const ca::math::impl::quick& a, const ca::u64 k, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

			const ca::math::impl::twin t = ca::math::impl::twin_of(k);
			return ca::math::impl::mul(a, {t._hi, t._lo, 0.0, true}, ca::math::impl::fast{});
		}

		inline auto div_integer(const ca::math::impl::quick& a, const ca::u64 k, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

			const ca::math::impl::twin t = ca::math::impl::twin_of(k);
			return ca::math::impl::div(a, {t._hi, t._lo, 0.0, true}, ca::math::impl::fast{});
		}

		inline auto abs(const ca::math::impl::quick& a) noexcept -> ca::math::impl::quick {
			return a._hi < 0.0 ? ca::math::impl::neg(a) : a;
		}

		inline auto ldexp(const ca::math::impl::quick& a, const ca::i64 k) noexcept -> ca::math::impl::quick {

			if (k < -1000 || k > 1000)
				return ca::math::impl::quick_invalid();
			const ca::f64 scale = ca::math::impl::power_of_two(static_cast<int>(k));
			const ca::f64 rad = k < 0 ? (a._rad * scale + ca::math::impl::QUICK_TINY) * ca::math::impl::QUICK_SAFE : a._rad * scale;
			return ca::math::impl::settle({a._hi * scale, a._lo * scale}, rad, a._valid);
		}

		/* @DOC a with its radius grown by 2^e. */
		inline auto widen(const ca::math::impl::quick& a, const ca::i64 e) noexcept -> ca::math::impl::quick {

			if (e > 1000)
				return ca::math::impl::quick_invalid();
			const ca::f64 grow = ca::math::impl::power_of_two(e < -1074 ? -1074 : static_cast<int>(e));
			return {a._hi, a._lo, (a._rad + grow) * ca::math::impl::QUICK_SAFE, a._valid};
		}

		/* @DOC The ball's midpoint is zero and its radius too. */
		inline auto is_zero(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> bool {
			return x._hi == 0.0 && x._rad == 0.0;
		}

		/* @DOC The ball holds only values of x's midpoint's sign. */
		inline auto is_signed(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> bool {
			return x._hi != 0.0 && (ca::math::impl::absolute(x._lo) + x._rad) * ca::math::impl::QUICK_SAFE < ca::math::impl::absolute(x._hi) * (1.0 - 0x1p-50);
		}

		/* @DOC e with |v| in [2^(e - 1), 2^e), v finite and nonzero. */
		inline auto binade(const ca::f64 v) noexcept -> ca::i64 {

			const ca::u64 bits = ca::bit_cast<ca::u64>(v) & ~(ca::u64{1} << 63U);
			const ca::i64 field = static_cast<ca::i64>(bits >> 52U);
			if (field != 0)
				return field - 1022;
			return -1074 + (64 - ca::countl_zero(bits));
		}

		/* @DOC An e with every value of the ball below 2^e in magnitude. */
		inline auto magnitude(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::i64 {

			const ca::f64 bound = (ca::math::impl::absolute(x._hi) + ca::math::impl::absolute(x._lo) + x._rad) * ca::math::impl::QUICK_SAFE;
			if (bound == 0.0)
				return -(ca::i64{1} << 60) + 1;
			return ca::math::impl::binade(bound);
		}

		/* @DOC The exponent of the midpoint: |mid| in [2^(e - 1), 2^e), about. */
		inline auto exponent(const ca::math::impl::quick& x) noexcept -> ca::i64 {
			return x._hi == 0.0 ? 0 : ca::math::impl::binade(x._hi);
		}

		/* @DOC The order of the midpoints: -1, 0 or 1. */
		inline auto compare(const ca::math::impl::quick& a, const ca::math::impl::quick& b, ca::math::impl::fast) noexcept -> int {

			if (a._hi != b._hi)
				return a._hi < b._hi ? -1 : 1;
			if (a._lo != b._lo)
				return a._lo < b._lo ? -1 : 1;
			return 0;
		}

		/* @DOC v, exact and nonzero, moved by 2^-90 of itself toward +inf when up, else toward -inf:
		   far below a unit of any format, far above the radius of the sum. */
		inline auto nudge(const ca::math::impl::quick& v, const bool up, ca::math::impl::fast) noexcept -> ca::math::impl::quick {

			if (!v._valid || v._hi == 0.0 || v._rad != 0.0)
				return ca::math::impl::quick_invalid();
			const ca::i64 e = ca::math::impl::binade(v._hi) - 91;
			if (e < -1000)
				return ca::math::impl::quick_invalid();
			const ca::f64 hair = ca::math::impl::power_of_two(static_cast<int>(e));
			return ca::math::impl::add(v, ca::math::impl::quick_double(up ? hair : -hair), ca::math::impl::fast{});
		}

		/* @DOC pi, ln 2, ln 10, ln sqrt(2 pi) and 2 / sqrt(pi). */
		[[nodiscard]] auto pi(ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto ln2(ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto ln10(ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto ln_sqrt_2pi(ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto two_over_sqrt_pi(ca::math::impl::fast) noexcept -> ca::math::impl::quick;

		/* @DOC The coefficient B_2k / (2k (2k - 1)) of Stirling's series; invalid beyond the 48
		   of the quick table. */
		[[nodiscard]] auto stirling(int k, ca::math::impl::fast) noexcept -> ca::math::impl::quick;

		/* @DOC x unchanged: quick balls have one precision. */
		inline auto narrow(const ca::math::impl::quick& x, ca::math::impl::fast, ca::math::impl::fast) noexcept -> ca::math::impl::quick {
			return x;
		}

		/* @DOC buffer (w little-endian limbs) 2^scale, rounded to a double-double. */
		[[nodiscard]] auto from_limbs(const ca::u64* buffer, int w, ca::i64 scale, bool negative, ca::math::impl::fast) noexcept -> ca::math::impl::quick;

		/* @DOC The exact value rounded to a normal number of f in direction mode, when every value
		   of the ball rounds the same and the result is normal; false otherwise. */
		[[nodiscard]] auto round(const ca::math::impl::quick& x, ca::math::impl::fast, ca::math::impl::format f, ca::math::impl::rounding mode, ca::math::impl::rounded& out) noexcept -> bool;

		/* @DOC The elementary functions on quick balls, as their multiprecision counterparts of
		   elementary.hpp; invalid out of their fast range (|x| from 700 for exp, from 2^20 for
		   the reduction by pi / 2). */
		[[nodiscard]] auto one(ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto mul_signed(const ca::math::impl::quick& a, ca::i64 k, ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto exp(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto expm1(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto log(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto log1p(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto atan(const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto atan2(const ca::math::impl::quick& y, const ca::math::impl::quick& x, ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto sin_reduced(const ca::math::impl::quick& r, ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto cos_reduced(const ca::math::impl::quick& r, ca::math::impl::fast) noexcept -> ca::math::impl::quick;
		[[nodiscard]] auto reduce_half_pi(ca::u64 m, ca::i64 e, bool negative, ca::math::impl::fast, int& quadrant) noexcept -> ca::math::impl::quick;

		/* @DOC MXCSR set to round to nearest, the previous value returned for quick_leave. */
		inline auto quick_enter(void) noexcept -> ca::u32 {

			ca::u32 control = 0U;
#if ca_architecture(x86_64)
			asm volatile("stmxcsr %0" : "=m"(control));
			if ((control & 0x6000U) != 0U) {
				const ca::u32 nearest = control & ~ca::u32{0x6000U};
				asm volatile("ldmxcsr %0" : : "m"(nearest));
			}
#endif
			return control;
		}

		/* @DOC MXCSR restored after quick_enter. */
		inline auto quick_leave(const ca::u32 control) noexcept -> void {

#if ca_architecture(x86_64)
			if ((control & 0x6000U) != 0U)
				asm volatile("ldmxcsr %0" : : "m"(control));
#else
			(void)control;
#endif
		}

		/* @DOC evaluate on quick balls, out of line: none of its floating-point operations moves
		   across the change of rounding direction around the call. */
		template <typename F>
		[[gnu::noinline]] auto quick_evaluate(F& evaluate) noexcept -> ca::math::impl::quick {
			return evaluate(ca::math::impl::fast{});
		}

		/* @DOC Ziv's strategy: evaluate(fast) on quick balls, then evaluate(n) at n = 2, 4, ...
		   MAX_LIMBS limbs, until the ball it gives rounds one way. */
		template <typename F>
		[[nodiscard]] auto ziv(const ca::math::impl::format f, const ca::math::impl::rounding mode, F&& evaluate) noexcept -> ca::math::impl::rounded {

			ca::math::impl::rounded out{};
#if ca_architecture(x86_64)
			const ca::u32 control = ca::math::impl::quick_enter();
			const ca::math::impl::quick q = ca::math::impl::quick_evaluate(evaluate);
			const bool decided = q._valid && ca::math::impl::round(q, ca::math::impl::fast{}, f, mode, out);
			ca::math::impl::quick_leave(control);
			if (decided)
				return out;
#endif
			int n = 2;
			for (;;) {
				const ca::math::impl::ball b = evaluate(n);
				if (b._valid && ca::math::impl::round(b, n, f, mode, out))
					return out;
				if (n == ca::math::impl::MAX_LIMBS)
					return ca::math::impl::round_midpoint(b, n, f, mode);
				n *= 2;
			}
		}

	} // namespace math::impl

} // namespace ca

#if ca_compiler(gcc)
#	pragma GCC pop_options
#endif

#endif // ca_primitives_math_impl_quick_hpp
