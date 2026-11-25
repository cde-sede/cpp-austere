#ifndef ca_primitives_math_floor_hpp
#define ca_primitives_math_floor_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FLOOR --------------------------------------------------------------

	namespace math {

		/* @DOC The largest integer not above x. */
		[[nodiscard]] inline auto floor(const ca::f32 x) noexcept -> ca::f32 {
			return ca::math::impl::floor(x);
		}

		[[nodiscard]] inline auto floor(const ca::f64 x) noexcept -> ca::f64 {
			return ca::math::impl::floor(x);
		}

		[[nodiscard]] inline auto floor(const long double x) noexcept -> long double {
			return ca::math::impl::floor(x);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_floor_hpp
