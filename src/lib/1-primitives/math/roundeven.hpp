#ifndef ca_primitives_math_roundeven_hpp
#define ca_primitives_math_roundeven_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ROUNDEVEN ----------------------------------------------------------

	namespace math {

		/* @DOC The nearest integer, halves to even. */
		[[nodiscard]] inline auto roundeven(const ca::f32 x) noexcept -> ca::f32 {
			return ca::math::impl::roundeven(x);
		}

		[[nodiscard]] inline auto roundeven(const ca::f64 x) noexcept -> ca::f64 {
			return ca::math::impl::roundeven(x);
		}

		[[nodiscard]] inline auto roundeven(const long double x) noexcept -> long double {
			return ca::math::impl::roundeven(x);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_roundeven_hpp
