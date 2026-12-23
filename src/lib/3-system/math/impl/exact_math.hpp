/* @DOC The exact functions of libm with errno: 1-primitives/math's (impl/exact.hpp), the status
   of those that can fail set as errno (ca's last error) as glibc's wrappers set it. What
   libca_runtime's fmod, floor, sqrt, ... are (src/runtime/math.cpp). Linux and Windows x86-64 only, and
   absent from an integer-only build (no SSE2). */
#ifndef ca_system_math_impl_exact_math_hpp
#define ca_system_math_impl_exact_math_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/math/impl/exact.hpp"
#include "3-system/math/impl/math_status.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- EXACT MATH ---------------------------------------------------------

	namespace sys::impl {

		/* @DOC fmod, remainder and remquo; errc::out_of_domain for y zero or x infinite. */
		template <typename T>
		[[nodiscard]] inline auto fmod(const T x, const T y) noexcept -> T {
			return ca::sys::impl::reported(ca::math::impl::fmod<T>, x, y);
		}

		template <typename T>
		[[nodiscard]] inline auto remainder(const T x, const T y) noexcept -> T {
			return ca::sys::impl::reported(ca::math::impl::remainder<T>, x, y);
		}

		template <typename T>
		[[nodiscard]] inline auto remquo(const T x, const T y, int* const quotient) noexcept -> T {
			return ca::math::impl::remquo(x, y, quotient);
		}

		/* @DOC sqrt; errc::out_of_domain below zero. */
		template <typename T>
		[[nodiscard]] inline auto sqrt(const T x) noexcept -> T {
			return ca::sys::impl::reported(ca::math::impl::sqrt<T>, x);
		}

		/* @DOC The integral roundings, which never fail. */
		template <typename T>
		[[nodiscard]] inline auto floor(const T x) noexcept -> T {
			return ca::math::impl::floor(x);
		}

		template <typename T>
		[[nodiscard]] inline auto ceil(const T x) noexcept -> T {
			return ca::math::impl::ceil(x);
		}

		template <typename T>
		[[nodiscard]] inline auto trunc(const T x) noexcept -> T {
			return ca::math::impl::trunc(x);
		}

		template <typename T>
		[[nodiscard]] inline auto round(const T x) noexcept -> T {
			return ca::math::impl::round(x);
		}

		template <typename T>
		[[nodiscard]] inline auto roundeven(const T x) noexcept -> T {
			return ca::math::impl::roundeven(x);
		}

		template <typename T>
		[[nodiscard]] inline auto rint(const T x) noexcept -> T {
			return ca::math::impl::rint(x);
		}

		template <typename T>
		[[nodiscard]] inline auto nearbyint(const T x) noexcept -> T {
			return ca::math::impl::nearbyint(x);
		}

		template <typename T>
		[[nodiscard]] inline auto lrint(const T x) noexcept -> ca::i64 {
			return ca::math::impl::lrint(x);
		}

		template <typename T>
		[[nodiscard]] inline auto lround(const T x) noexcept -> ca::i64 {
			return ca::math::impl::lround(x);
		}

		/* @DOC fmin, fmax and fdim; errc::out_of_range when fdim overflows. */
		template <typename T>
		[[nodiscard]] inline auto fmin(const T x, const T y) noexcept -> T {
			return ca::math::impl::fmin(x, y);
		}

		template <typename T>
		[[nodiscard]] inline auto fmax(const T x, const T y) noexcept -> T {
			return ca::math::impl::fmax(x, y);
		}

		template <typename T>
		[[nodiscard]] inline auto fdim(const T x, const T y) noexcept -> T {
			return ca::sys::impl::reported(ca::math::impl::fdim<T>, x, y);
		}

		/* @DOC fma, and fma without the instruction; float and double. */
		template <typename T>
		[[nodiscard]] inline auto fma(const T x, const T y, const T z) noexcept -> T {
			return ca::math::impl::fma(x, y, z);
		}

		template <typename T>
		[[nodiscard]] inline auto fma_software(const T x, const T y, const T z) noexcept -> T {
			return ca::math::impl::fma_software(x, y, z);
		}

		/* @DOC x 2^n; errc::out_of_range when finite nonzero x becomes zero or infinite. */
		template <typename T>
		[[nodiscard]] inline auto scalbln(const T x, const long n) noexcept -> T {
			return ca::sys::impl::reported(ca::math::impl::scalbln<T>, x, n);
		}

		/* @DOC The parts of x: frexp, modf, logb and ilogb (errc::out_of_domain for zero, infinite
		   and NaN). */
		template <typename T>
		[[nodiscard]] inline auto frexp(const T x, int* const exponent) noexcept -> T {
			return ca::math::impl::frexp(x, exponent);
		}

		template <typename T>
		[[nodiscard]] inline auto modf(const T x, T* const whole) noexcept -> T {
			return ca::math::impl::modf(x, whole);
		}

		template <typename T>
		[[nodiscard]] inline auto logb(const T x) noexcept -> T {
			return ca::math::impl::logb(x);
		}

		template <typename T>
		[[nodiscard]] inline auto ilogb(const T x) noexcept -> int {
			return ca::sys::impl::reported(ca::math::impl::ilogb<T>, x);
		}

		/* @DOC The neighbor of x toward y; errc::out_of_range when it is infinite or subnormal. */
		template <typename T>
		[[nodiscard]] inline auto nextafter(const T x, const T y) noexcept -> T {
			return ca::sys::impl::reported(ca::math::impl::nextafter<T>, x, y);
		}

	} // namespace sys::impl

} // namespace ca

#endif

#endif // ca_system_math_impl_exact_math_hpp
