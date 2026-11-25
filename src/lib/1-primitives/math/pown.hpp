#ifndef ca_primitives_math_pown_hpp
#define ca_primitives_math_pown_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- POWN ---------------------------------------------------------------

	namespace math {

		/* @DOC x^n, n an integer. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto pown(const ca::f32 x, const long long n) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::pown(x, n, ignored);
		}

		[[nodiscard]] inline auto pown(const ca::f64 x, const long long n) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::pown(x, n, ignored);
		}

		[[nodiscard]] inline auto pown(const long double x, const long long n) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::pown(x, n, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_pown_hpp
