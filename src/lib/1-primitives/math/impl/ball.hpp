/* @DOC Ball arithmetic: the engine of the correctly rounded math. A ball is a midpoint, a
   binary number of n 64-bit limbs, and a radius bounding its distance to the exact value. Every
   operation truncates its midpoint to n limbs and adds what it lost, and what its operands' radii
   can change, to the radius: the exact value is always inside. ziv (quick.hpp) evaluates a
   function at 128 bits, rounds both ends of the ball and returns when they agree, else doubles
   n, up to MAX_LIMBS. Integers only. */
#ifndef ca_primitives_math_impl_ball_hpp
#define ca_primitives_math_impl_ball_hpp

#include "1-primitives/config/compiler.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u64.hpp"

/* Layer 1 calls nothing outside ca: reals are copied and cleared by loops the compiler keeps,
   never turned into memcpy or memset, and nothing here has a stack protector. */
#if ca_compiler(gcc)
#	pragma GCC push_options
#	pragma GCC optimize("no-tree-loop-distribute-patterns", "no-stack-protector")
#endif


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- BALL ---------------------------------------------------------------

	namespace math::impl {

		/* @DOC The exact product of two limbs, and its signed counterpart. */
		__extension__ typedef unsigned __int128 wide;
		__extension__ typedef __int128 signed_wide;

		/* @DOC The most limbs of a working precision. */
		inline constexpr int MAX_LIMBS = 32;

		/* @DOC Limbs of a real: a working precision and the guard limbs of its operations. */
		inline constexpr int REAL_LIMBS = MAX_LIMBS + 2;

#if ca_compiler(clang)
#	pragma clang attribute push(__attribute__((no_builtin)), apply_to = function)
#endif

		/* @DOC (-1)^_negative 0.L 2^_exponent, L the limbs _limbs[n - 1] (the top bit set) down
		   to _limbs[0]; zero when _limbs[n - 1] is. */
		struct real final {
				using self = ca::math::impl::real;
				ca::u64 _limbs[ca::math::impl::REAL_LIMBS];
				ca::i64 _exponent;
				bool _negative;

			// -- public lifecycle -------------------------------------------

				/* @DOC Zero. */
				constexpr real(void) noexcept
				: _exponent{0}, _negative{false} {
					for (int i = 0; i < ca::math::impl::REAL_LIMBS; ++i)
						_limbs[i] = 0U;
				}

				constexpr real(const self& other) noexcept
				: _exponent{other._exponent}, _negative{other._negative} {
					for (int i = 0; i < ca::math::impl::REAL_LIMBS; ++i)
						_limbs[i] = other._limbs[i];
				}

			// -- assignment operators ---------------------------------------

				constexpr auto operator=(const self& other) noexcept -> self& {

					for (int i = 0; i < ca::math::impl::REAL_LIMBS; ++i)
						_limbs[i] = other._limbs[i];
					_exponent = other._exponent;
					_negative = other._negative;
					return *this;
				}
		}; // struct real

		/* @DOC The first count limbs of buffer set to zero. */
		constexpr auto clear(ca::u64* const buffer, const int count) noexcept -> void {
			for (int i = 0; i < count; ++i)
				buffer[i] = 0U;
		}

#if ca_compiler(clang)
#	pragma clang attribute pop
#endif

		/* @DOC At most _m 2^_e, _m below 2^32; zero when _m is. */
		struct radius final {
				using self = ca::math::impl::radius;
				ca::u64 _m;
				ca::i64 _e;
		}; // struct radius

		/* @DOC The exact value lies within _rad of _mid; _valid false when an operation could not
		   bound it (a divisor or a square root's operand straddling zero). */
		struct ball final {
				using self = ca::math::impl::ball;
				ca::math::impl::real _mid;
				ca::math::impl::radius _rad;
				bool _valid;
		}; // struct ball

		/* @DOC A binary floating-point format: significand bits (the integer bit counted), the least
		   and the largest exponent of a normal number, 1.f 2^e. */
		struct format final {
				using self = ca::math::impl::format;
				int _precision;
				int _min_exponent;
				int _max_exponent;
		}; // struct format

		/* @DOC binary32. */
		inline constexpr ca::math::impl::format BINARY32{24, -126, 127};

		/* @DOC binary64. */
		inline constexpr ca::math::impl::format BINARY64{53, -1022, 1023};

		/* @DOC x87 80-bit extended. */
		inline constexpr ca::math::impl::format EXTENDED{64, -16382, 16383};

		/* @DOC The IEEE 754 rounding directions, numbered as MXCSR and the x87 control word. */
		enum class rounding : int {
			nearest = 0,
			down = 1,
			up = 2,
			zero = 3,
		}; // enum class rounding

		/* @DOC A value rounded to a format: zero, finite (_significand 2^_exponent, the
		   significand below 2^precision; subnormal when it is below 2^(precision - 1)) or
		   infinite, whether rounding changed it, and whether it overflowed. */
		struct rounded final {
				using self = ca::math::impl::rounded;
				ca::u64 _significand;
				ca::i64 _exponent;
				bool _negative;
				bool _infinite;
				bool _inexact;
				bool _overflow;
		}; // struct rounded

		/* @DOC Zero. */
		[[nodiscard]] auto zero(void) noexcept -> ca::math::impl::ball;

		/* @DOC significand 2^exponent, exact. */
		[[nodiscard]] auto exact(ca::u64 significand, ca::i64 exponent, bool negative, int n) noexcept -> ca::math::impl::ball;

		/* @DOC An unsigned integer, exact. */
		[[nodiscard]] auto integer(ca::u64 value, int n) noexcept -> ca::math::impl::ball;

		/* @DOC A table constant: 0.limbs 2^exponent, limbs most significant first. */
		[[nodiscard]] auto constant(const ca::u64* limbs, int exponent, int n) noexcept -> ca::math::impl::ball;

		/* @DOC pi, ln 2, ln 10, ln sqrt(2 pi) and 2 / sqrt(pi). */
		[[nodiscard]] auto pi(int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto ln2(int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto ln10(int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto ln_sqrt_2pi(int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto two_over_sqrt_pi(int n) noexcept -> ca::math::impl::ball;

		/* @DOC The coefficient B_2k / (2k (2k - 1)) of Stirling's series, k from 1 to
		   STIRLING_COUNT. */
		[[nodiscard]] auto stirling(int k, int n) noexcept -> ca::math::impl::ball;

		/* @DOC x, a ball at from limbs, at to limbs (to at most from), its truncation added to the
		   radius. */
		[[nodiscard]] auto narrow(const ca::math::impl::ball& x, int from, int to) noexcept -> ca::math::impl::ball;

		/* @DOC The ball's midpoint is zero and its radius too. */
		[[nodiscard]] auto is_zero(const ca::math::impl::ball& x, int n) noexcept -> bool;

		/* @DOC The ball holds only values of x's midpoint's sign. */
		[[nodiscard]] auto is_signed(const ca::math::impl::ball& x, int n) noexcept -> bool;

		/* @DOC An e with every value of the ball below 2^e in magnitude. */
		[[nodiscard]] auto magnitude(const ca::math::impl::ball& x, int n) noexcept -> ca::i64;

		/* @DOC The exponent of the midpoint: |mid| in [2^(e - 1), 2^e). */
		[[nodiscard]] auto exponent(const ca::math::impl::ball& x) noexcept -> ca::i64;

		/* @DOC The operations; each result's radius covers its operands' and its own truncation. */
		[[nodiscard]] auto add(const ca::math::impl::ball& a, const ca::math::impl::ball& b, int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto sub(const ca::math::impl::ball& a, const ca::math::impl::ball& b, int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto mul(const ca::math::impl::ball& a, const ca::math::impl::ball& b, int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto div(const ca::math::impl::ball& a, const ca::math::impl::ball& b, int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto sqrt(const ca::math::impl::ball& a, int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto mul_integer(const ca::math::impl::ball& a, ca::u64 k, int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto div_integer(const ca::math::impl::ball& a, ca::u64 k, int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto neg(const ca::math::impl::ball& a) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto abs(const ca::math::impl::ball& a) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto ldexp(const ca::math::impl::ball& a, ca::i64 k) noexcept -> ca::math::impl::ball;

		/* @DOC a with its radius grown by 2^e. */
		[[nodiscard]] auto widen(const ca::math::impl::ball& a, ca::i64 e) noexcept -> ca::math::impl::ball;

		/* @DOC buffer (w little-endian limbs) 2^scale, truncated to n limbs. */
		[[nodiscard]] auto from_limbs(const ca::u64* buffer, int w, ca::i64 scale, bool negative, int n) noexcept -> ca::math::impl::ball;

		/* @DOC The order of the midpoints: -1, 0 or 1. */
		[[nodiscard]] auto compare(const ca::math::impl::ball& a, const ca::math::impl::ball& b, int n) noexcept -> int;

		/* @DOC Whether the ball is exact (no radius) with a nonzero midpoint of at most 64
		   significant bits: odd 2^e, odd odd. */
		[[nodiscard]] auto exact_value(const ca::math::impl::ball& a, int n, ca::u64& odd, ca::i64& e) noexcept -> bool;

		/* @DOC v, exact and nonzero, moved by far less than a unit of any format, toward +inf when up,
		   else toward -inf: it rounds as v + d does, for every tiny d of that sign. */
		[[nodiscard]] auto nudge(const ca::math::impl::ball& v, bool up, int n) noexcept -> ca::math::impl::ball;

		/* @DOC The midpoint rounded to the nearest integer, ties away, when it fits 63 bits. */
		[[nodiscard]] auto nearest_integer(const ca::math::impl::ball& a, int n, ca::i64& out) noexcept -> bool;

		/* @DOC The exact value rounded to f in direction mode, when every value of the ball rounds the
		   same; false otherwise. */
		[[nodiscard]] auto round(const ca::math::impl::ball& x, int n, ca::math::impl::format f, ca::math::impl::rounding mode, ca::math::impl::rounded& out) noexcept -> bool;

		/* @DOC The midpoint rounded, when the ball never decides (an exact case not caught). */
		[[nodiscard]] auto round_midpoint(const ca::math::impl::ball& x, int n, ca::math::impl::format f, ca::math::impl::rounding mode) noexcept -> ca::math::impl::rounded;

	} // namespace math::impl

} // namespace ca

#if ca_compiler(gcc)
#	pragma GCC pop_options
#endif

#endif // ca_primitives_math_impl_ball_hpp
