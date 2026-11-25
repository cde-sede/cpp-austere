#ifndef ca_primitives_math_ilogb_hpp
#define ca_primitives_math_ilogb_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ILOGB --------------------------------------------------------------

	namespace math {

		/* @DOC The exponent of x as an int; INT_MIN at 0 and NaN, INT_MAX at the infinities. */
		[[nodiscard]] inline auto ilogb(const ca::f32 x) noexcept -> int {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::ilogb(x, ignored);
		}

		[[nodiscard]] inline auto ilogb(const ca::f64 x) noexcept -> int {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::ilogb(x, ignored);
		}

		[[nodiscard]] inline auto ilogb(const long double x) noexcept -> int {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::ilogb(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_ilogb_hpp
