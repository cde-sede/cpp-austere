/* @DOC The functions of libm whose result IEEE 754 fixes to the bit: what ca::math::floor,
   ca::math::sqrt, ... are, and libca_runtime's fmod, floor, sqrt, ... (3-system/math, which
   sets errno from the status), what compilers lower __builtin_fmod and the others to when no
   instruction does it. Each is a template instantiated for float, double and long double (x87
   80-bit), behaving as glibc's: the same results, NaNs included; those that can fail report in
   status what glibc's wrappers set errno to. Linux and Windows x86-64 only (with mingw's
   long double, x87 as well), and absent from an integer-only build (no SSE2). */
#ifndef ca_primitives_math_impl_exact_hpp
#define ca_primitives_math_impl_exact_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/math/impl/functions.hpp"

/* @DOC 1 where the exact functions exist: Linux and Windows x86-64 with SSE2. */
#define ca_math_exact_available() ((ca_platform(linux) || ca_platform(windows)) && ca_architecture(x86_64) && ca_target_feature(sse2))


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- EXACT MATH ---------------------------------------------------------

	namespace math::impl {

		/* @DOC x - n y, n the quotient truncated: the x87 fprem loop, exact. status::domain for y
		   zero or x infinite. */
		template <typename T>
		[[nodiscard]] auto fmod(T x, T y, ca::math::impl::status& s) noexcept -> T;

		/* @DOC x - n y, n the quotient rounded to even: the x87 fprem1 loop, exact. status::domain
		   as fmod. */
		template <typename T>
		[[nodiscard]] auto remainder(T x, T y, ca::math::impl::status& s) noexcept -> T;

		/* @DOC remainder, and in quotient the sign and the 3 low bits of n. */
		template <typename T>
		[[nodiscard]] auto remquo(T x, T y, int* quotient) noexcept -> T;

		/* @DOC The square root, correctly rounded. status::domain below zero. */
		template <typename T>
		[[nodiscard]] auto sqrt(T x, ca::math::impl::status& s) noexcept -> T;

		/* @DOC The integer below x, as T. */
		template <typename T>
		[[nodiscard]] auto floor(T x) noexcept -> T;

		/* @DOC The integer above x, as T. */
		template <typename T>
		[[nodiscard]] auto ceil(T x) noexcept -> T;

		/* @DOC x without its fraction. */
		template <typename T>
		[[nodiscard]] auto trunc(T x) noexcept -> T;

		/* @DOC The nearest integer, halves away from zero. */
		template <typename T>
		[[nodiscard]] auto round(T x) noexcept -> T;

		/* @DOC The nearest integer, halves to even. */
		template <typename T>
		[[nodiscard]] auto roundeven(T x) noexcept -> T;

		/* @DOC The integer x rounds to in the current rounding mode, inexact raised. */
		template <typename T>
		[[nodiscard]] auto rint(T x) noexcept -> T;

		/* @DOC rint, the floating-point exception flags left as they were. */
		template <typename T>
		[[nodiscard]] auto nearbyint(T x) noexcept -> T;

		/* @DOC rint as an integer; out of range or NaN, the integer indefinite (-2^63). */
		template <typename T>
		[[nodiscard]] auto lrint(T x) noexcept -> ca::i64;

		/* @DOC round as an integer; out of range or NaN as lrint. */
		template <typename T>
		[[nodiscard]] auto lround(T x) noexcept -> ca::i64;

		/* @DOC The smaller; a quiet NaN only when both are. */
		template <typename T>
		[[nodiscard]] auto fmin(T x, T y) noexcept -> T;

		/* @DOC The larger; a quiet NaN only when both are. */
		template <typename T>
		[[nodiscard]] auto fmax(T x, T y) noexcept -> T;

		/* @DOC x - y when positive, else zero. status::range when it overflows. */
		template <typename T>
		[[nodiscard]] auto fdim(T x, T y, ca::math::impl::status& s) noexcept -> T;

		/* @DOC x y + z, rounded once: the FMA instruction when the CPU has it, else exact integer
		   arithmetic rounded to odd into long double, then to T. float and double. */
		template <typename T>
		[[nodiscard]] auto fma(T x, T y, T z) noexcept -> T;

		/* @DOC fma without the instruction, as on CPUs lacking it. */
		template <typename T>
		[[nodiscard]] auto fma_software(T x, T y, T z) noexcept -> T;

		/* @DOC x 2^n, rounded once: ldexp, scalbn and scalbln. status::range when finite nonzero x
		   becomes zero or infinite. */
		template <typename T>
		[[nodiscard]] auto scalbln(T x, long n, ca::math::impl::status& s) noexcept -> T;

		/* @DOC x as m 2^e, |m| in [0.5, 1); e in exponent. */
		template <typename T>
		[[nodiscard]] auto frexp(T x, int* exponent) noexcept -> T;

		/* @DOC The fraction of x, signed as x; the integer part in whole. */
		template <typename T>
		[[nodiscard]] auto modf(T x, T* whole) noexcept -> T;

		/* @DOC The exponent of x as T, subnormals' true one; -inf for zero. */
		template <typename T>
		[[nodiscard]] auto logb(T x) noexcept -> T;

		/* @DOC The exponent of x as int; INT_MIN for zero and NaN, INT_MAX for infinities, each
		   status::domain. */
		template <typename T>
		[[nodiscard]] auto ilogb(T x, ca::math::impl::status& s) noexcept -> int;

		/* @DOC The neighbor of x toward y. status::range when it is infinite or subnormal. */
		template <typename T>
		[[nodiscard]] auto nextafter(T x, T y, ca::math::impl::status& s) noexcept -> T;

	} // namespace math::impl

} // namespace ca

#endif // ca_primitives_math_impl_exact_hpp
