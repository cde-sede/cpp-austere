#ifndef ca_primitives_math_nextafter_hpp
#define ca_primitives_math_nextafter_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- NEXTAFTER ----------------------------------------------------------

	namespace math {

		/* @DOC The neighbor of x toward y; y when they are equal. */
		[[nodiscard]] inline auto nextafter(const ca::f32 x, const ca::f32 y) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::nextafter(x, y, ignored);
		}

		[[nodiscard]] inline auto nextafter(const ca::f64 x, const ca::f64 y) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::nextafter(x, y, ignored);
		}

		[[nodiscard]] inline auto nextafter(const long double x, const long double y) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::nextafter(x, y, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_nextafter_hpp
