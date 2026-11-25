/* The transcendental functions of libm for programs linked without it, correctly rounded:
   ca::math::impl's (1-primitives/math), errno set from their status as glibc's wrappers set it
   (3-system/math/impl/math_status). C23's names in double, float (f) and long double (l), GNU's
   sincos, which compilers make of a sin and a cos of the same operand, and POSIX's signgam,
   which lgamma sets, with lgamma_r. */

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"
#include "3-system/math/impl/math_status.hpp"

#if ca_platform(linux) && ca_architecture(x86_64) && ca_target_feature(sse2)

extern "C" {

	auto exp(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp<ca::f64>, x);
	}

	auto expf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp<ca::f32>, x);
	}

	auto expl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp<long double>, x);
	}

	auto exp2(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp2<ca::f64>, x);
	}

	auto exp2f(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp2<ca::f32>, x);
	}

	auto exp2l(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp2<long double>, x);
	}

	auto exp10(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp10<ca::f64>, x);
	}

	auto exp10f(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp10<ca::f32>, x);
	}

	auto exp10l(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp10<long double>, x);
	}

	auto expm1(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::expm1<ca::f64>, x);
	}

	auto expm1f(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::expm1<ca::f32>, x);
	}

	auto expm1l(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::expm1<long double>, x);
	}

	auto exp2m1(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp2m1<ca::f64>, x);
	}

	auto exp2m1f(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp2m1<ca::f32>, x);
	}

	auto exp2m1l(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp2m1<long double>, x);
	}

	auto exp10m1(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp10m1<ca::f64>, x);
	}

	auto exp10m1f(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp10m1<ca::f32>, x);
	}

	auto exp10m1l(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::exp10m1<long double>, x);
	}

	auto log(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log<ca::f64>, x);
	}

	auto logf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log<ca::f32>, x);
	}

	auto logl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log<long double>, x);
	}

	auto log2(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log2<ca::f64>, x);
	}

	auto log2f(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log2<ca::f32>, x);
	}

	auto log2l(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log2<long double>, x);
	}

	auto log10(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log10<ca::f64>, x);
	}

	auto log10f(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log10<ca::f32>, x);
	}

	auto log10l(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log10<long double>, x);
	}

	auto log1p(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log1p<ca::f64>, x);
	}

	auto log1pf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log1p<ca::f32>, x);
	}

	auto log1pl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log1p<long double>, x);
	}

	auto log2p1(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log2p1<ca::f64>, x);
	}

	auto log2p1f(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log2p1<ca::f32>, x);
	}

	auto log2p1l(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log2p1<long double>, x);
	}

	auto log10p1(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log10p1<ca::f64>, x);
	}

	auto log10p1f(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log10p1<ca::f32>, x);
	}

	auto log10p1l(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::log10p1<long double>, x);
	}

	auto sin(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::sin<ca::f64>, x);
	}

	auto sinf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::sin<ca::f32>, x);
	}

	auto sinl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::sin<long double>, x);
	}

	auto cos(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cos<ca::f64>, x);
	}

	auto cosf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cos<ca::f32>, x);
	}

	auto cosl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cos<long double>, x);
	}

	auto tan(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tan<ca::f64>, x);
	}

	auto tanf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tan<ca::f32>, x);
	}

	auto tanl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tan<long double>, x);
	}

	auto sinpi(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::sinpi<ca::f64>, x);
	}

	auto sinpif(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::sinpi<ca::f32>, x);
	}

	auto sinpil(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::sinpi<long double>, x);
	}

	auto cospi(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cospi<ca::f64>, x);
	}

	auto cospif(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cospi<ca::f32>, x);
	}

	auto cospil(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cospi<long double>, x);
	}

	auto tanpi(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tanpi<ca::f64>, x);
	}

	auto tanpif(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tanpi<ca::f32>, x);
	}

	auto tanpil(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tanpi<long double>, x);
	}

	auto asin(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::asin<ca::f64>, x);
	}

	auto asinf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::asin<ca::f32>, x);
	}

	auto asinl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::asin<long double>, x);
	}

	auto acos(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::acos<ca::f64>, x);
	}

	auto acosf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::acos<ca::f32>, x);
	}

	auto acosl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::acos<long double>, x);
	}

	auto atan(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atan<ca::f64>, x);
	}

	auto atanf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atan<ca::f32>, x);
	}

	auto atanl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atan<long double>, x);
	}

	auto asinpi(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::asinpi<ca::f64>, x);
	}

	auto asinpif(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::asinpi<ca::f32>, x);
	}

	auto asinpil(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::asinpi<long double>, x);
	}

	auto acospi(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::acospi<ca::f64>, x);
	}

	auto acospif(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::acospi<ca::f32>, x);
	}

	auto acospil(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::acospi<long double>, x);
	}

	auto atanpi(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atanpi<ca::f64>, x);
	}

	auto atanpif(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atanpi<ca::f32>, x);
	}

	auto atanpil(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atanpi<long double>, x);
	}

	auto sinh(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::sinh<ca::f64>, x);
	}

	auto sinhf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::sinh<ca::f32>, x);
	}

	auto sinhl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::sinh<long double>, x);
	}

	auto cosh(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cosh<ca::f64>, x);
	}

	auto coshf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cosh<ca::f32>, x);
	}

	auto coshl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cosh<long double>, x);
	}

	auto tanh(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tanh<ca::f64>, x);
	}

	auto tanhf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tanh<ca::f32>, x);
	}

	auto tanhl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tanh<long double>, x);
	}

	auto asinh(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::asinh<ca::f64>, x);
	}

	auto asinhf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::asinh<ca::f32>, x);
	}

	auto asinhl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::asinh<long double>, x);
	}

	auto acosh(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::acosh<ca::f64>, x);
	}

	auto acoshf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::acosh<ca::f32>, x);
	}

	auto acoshl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::acosh<long double>, x);
	}

	auto atanh(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atanh<ca::f64>, x);
	}

	auto atanhf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atanh<ca::f32>, x);
	}

	auto atanhl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atanh<long double>, x);
	}

	auto cbrt(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cbrt<ca::f64>, x);
	}

	auto cbrtf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cbrt<ca::f32>, x);
	}

	auto cbrtl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::cbrt<long double>, x);
	}

	auto rsqrt(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::rsqrt<ca::f64>, x);
	}

	auto rsqrtf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::rsqrt<ca::f32>, x);
	}

	auto rsqrtl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::rsqrt<long double>, x);
	}

	auto atan2(const double y, const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atan2<ca::f64>, y, x);
	}

	auto atan2f(const float y, const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atan2<ca::f32>, y, x);
	}

	auto atan2l(const long double y, const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atan2<long double>, y, x);
	}

	auto atan2pi(const double y, const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atan2pi<ca::f64>, y, x);
	}

	auto atan2pif(const float y, const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atan2pi<ca::f32>, y, x);
	}

	auto atan2pil(const long double y, const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::atan2pi<long double>, y, x);
	}

	auto hypot(const double x, const double y) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::hypot<ca::f64>, x, y);
	}

	auto hypotf(const float x, const float y) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::hypot<ca::f32>, x, y);
	}

	auto hypotl(const long double x, const long double y) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::hypot<long double>, x, y);
	}

	auto pow(const double x, const double y) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::pow<ca::f64>, x, y);
	}

	auto powf(const float x, const float y) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::pow<ca::f32>, x, y);
	}

	auto powl(const long double x, const long double y) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::pow<long double>, x, y);
	}

	auto powr(const double x, const double y) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::powr<ca::f64>, x, y);
	}

	auto powrf(const float x, const float y) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::powr<ca::f32>, x, y);
	}

	auto powrl(const long double x, const long double y) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::powr<long double>, x, y);
	}

	auto pown(const double x, const long long n) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::pown<ca::f64>, x, n);
	}

	auto pownf(const float x, const long long n) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::pown<ca::f32>, x, n);
	}

	auto pownl(const long double x, const long long n) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::pown<long double>, x, n);
	}

	auto rootn(const double x, const long long n) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::rootn<ca::f64>, x, n);
	}

	auto rootnf(const float x, const long long n) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::rootn<ca::f32>, x, n);
	}

	auto rootnl(const long double x, const long long n) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::rootn<long double>, x, n);
	}

	auto compoundn(const double x, const long long n) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::compoundn<ca::f64>, x, n);
	}

	auto compoundnf(const float x, const long long n) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::compoundn<ca::f32>, x, n);
	}

	auto compoundnl(const long double x, const long long n) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::compoundn<long double>, x, n);
	}

	auto erf(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::erf<ca::f64>, x);
	}

	auto erff(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::erf<ca::f32>, x);
	}

	auto erfl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::erf<long double>, x);
	}

	auto erfc(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::erfc<ca::f64>, x);
	}

	auto erfcf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::erfc<ca::f32>, x);
	}

	auto erfcl(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::erfc<long double>, x);
	}

	auto tgamma(const double x) noexcept -> double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tgamma<ca::f64>, x);
	}

	auto tgammaf(const float x) noexcept -> float { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tgamma<ca::f32>, x);
	}

	auto tgammal(const long double x) noexcept -> long double { // ns-leak: ignore
		return ca::sys::impl::reported(ca::math::impl::tgamma<long double>, x);
	}

	/* The sign of gamma at the last lgamma (POSIX). */
	int signgam = 0; // ns-leak: ignore

	auto lgamma_r(const double x, int* const sign) noexcept -> double { // ns-leak: ignore

		ca::math::impl::status s = ca::math::impl::status::none;
		const double result = ca::math::impl::lgamma(x, *sign, s);
		ca::sys::impl::set_math_error(s);
		return result;
	}

	auto lgammaf_r(const float x, int* const sign) noexcept -> float { // ns-leak: ignore

		ca::math::impl::status s = ca::math::impl::status::none;
		const float result = ca::math::impl::lgamma(x, *sign, s);
		ca::sys::impl::set_math_error(s);
		return result;
	}

	auto lgammal_r(const long double x, int* const sign) noexcept -> long double { // ns-leak: ignore

		ca::math::impl::status s = ca::math::impl::status::none;
		const long double result = ca::math::impl::lgamma(x, *sign, s);
		ca::sys::impl::set_math_error(s);
		return result;
	}

	auto lgamma(const double x) noexcept -> double { // ns-leak: ignore
		return lgamma_r(x, &signgam);
	}

	auto lgammaf(const float x) noexcept -> float { // ns-leak: ignore
		return lgammaf_r(x, &signgam);
	}

	auto lgammal(const long double x) noexcept -> long double { // ns-leak: ignore
		return lgammal_r(x, &signgam);
	}

	auto sincos(const double x, double* const sine, double* const cosine) noexcept -> void { // ns-leak: ignore

		*sine = ca::sys::impl::reported(ca::math::impl::sin<ca::f64>, x);
		*cosine = ca::sys::impl::reported(ca::math::impl::cos<ca::f64>, x);
	}

	auto sincosf(const float x, float* const sine, float* const cosine) noexcept -> void { // ns-leak: ignore

		*sine = ca::sys::impl::reported(ca::math::impl::sin<ca::f32>, x);
		*cosine = ca::sys::impl::reported(ca::math::impl::cos<ca::f32>, x);
	}

	auto sincosl(const long double x, long double* const sine, long double* const cosine) noexcept -> void { // ns-leak: ignore

		*sine = ca::sys::impl::reported(ca::math::impl::sin<long double>, x);
		*cosine = ca::sys::impl::reported(ca::math::impl::cos<long double>, x);
	}

} // extern "C"

#endif
