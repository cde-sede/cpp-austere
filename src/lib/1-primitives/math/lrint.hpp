#ifndef ca_primitives_math_lrint_hpp
#define ca_primitives_math_lrint_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LRINT --------------------------------------------------------------

	namespace math {

		/* @DOC rint as a 64-bit integer; -2^63 when out of range or NaN. */
		[[nodiscard]] inline auto lrint(const ca::f32 x) noexcept -> ca::i64 {
			return ca::math::impl::lrint(x);
		}

		[[nodiscard]] inline auto lrint(const ca::f64 x) noexcept -> ca::i64 {
			return ca::math::impl::lrint(x);
		}

		[[nodiscard]] inline auto lrint(const long double x) noexcept -> ca::i64 {
			return ca::math::impl::lrint(x);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_lrint_hpp
