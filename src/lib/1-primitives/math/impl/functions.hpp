/* @DOC The correctly rounded functions, each a template instantiated for float, double and long
   double (x87 80-bit): the exact value rounded once, in the current rounding mode, special
   operands as C23 Annex F says. What C would report in errno comes back in status. Absent from
   an integer-only build. */
#ifndef ca_primitives_math_impl_functions_hpp
#define ca_primitives_math_impl_functions_hpp

#include "1-primitives/config/architecture.hpp"

/* @DOC 1 where the math functions exist: floating-point registers, and long double the x87
   80-bit format (x86-64); 0 elsewhere for now. */
#define ca_math_available() (ca_target_feature(floats) && __LDBL_MANT_DIG__ == 64 && __SIZEOF_LONG_DOUBLE__ == 16)


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FUNCTIONS ----------------------------------------------------------

	namespace math::impl {

		/* @DOC What errno would say: an operand outside the domain (EDOM), a pole, an infinite
		   result from a finite operand, or one that overflows or underflows (ERANGE). */
		enum class status : int {
			none = 0,
			domain = 1,
			pole = 2,
			range = 3,
		}; // enum class status

		/* @DOC e^x, 2^x, 10^x, and each minus 1. */
		template <typename T>
		[[nodiscard]] auto exp(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto exp2(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto exp10(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto expm1(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto exp2m1(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto exp10m1(T x, ca::math::impl::status& s) noexcept -> T;

		/* @DOC Logarithms in base e, 2 and 10, of x and of 1 + x. */
		template <typename T>
		[[nodiscard]] auto log(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto log2(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto log10(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto log1p(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto log2p1(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto log10p1(T x, ca::math::impl::status& s) noexcept -> T;

		/* @DOC Trigonometric functions, of radians and of half-turns (x pi). */
		template <typename T>
		[[nodiscard]] auto sin(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto cos(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto tan(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto sinpi(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto cospi(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto tanpi(T x, ca::math::impl::status& s) noexcept -> T;

		/* @DOC Inverse trigonometric functions, in radians and in half-turns. */
		template <typename T>
		[[nodiscard]] auto asin(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto acos(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto atan(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto atan2(T y, T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto asinpi(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto acospi(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto atanpi(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto atan2pi(T y, T x, ca::math::impl::status& s) noexcept -> T;

		/* @DOC Hyperbolic functions and their inverses. */
		template <typename T>
		[[nodiscard]] auto sinh(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto cosh(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto tanh(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto asinh(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto acosh(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto atanh(T x, ca::math::impl::status& s) noexcept -> T;

		/* @DOC Roots: cube root, sqrt(x^2 + y^2) and 1 / sqrt x. */
		template <typename T>
		[[nodiscard]] auto cbrt(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto hypot(T x, T y, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto rsqrt(T x, ca::math::impl::status& s) noexcept -> T;

		/* @DOC Powers: x^y (pow, and powr defined only for x >= 0 as e^(y ln x)), x^n, x^(1/n),
		   (1 + x)^n. */
		template <typename T>
		[[nodiscard]] auto pow(T x, T y, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto powr(T x, T y, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto pown(T x, long long n, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto rootn(T x, long long n, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto compoundn(T x, long long n, ca::math::impl::status& s) noexcept -> T;

		/* @DOC The error function and its complement 1 - erf x. */
		template <typename T>
		[[nodiscard]] auto erf(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto erfc(T x, ca::math::impl::status& s) noexcept -> T;

		/* @DOC The gamma function, and ln |gamma x|, the sign of gamma x in sign (1 at the poles). */
		template <typename T>
		[[nodiscard]] auto tgamma(T x, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto lgamma(T x, int& sign, ca::math::impl::status& s) noexcept -> T;
		template <typename T>
		[[nodiscard]] auto lgamma(T x, ca::math::impl::status& s) noexcept -> T;

	} // namespace math::impl

} // namespace ca

#endif // ca_primitives_math_impl_functions_hpp
