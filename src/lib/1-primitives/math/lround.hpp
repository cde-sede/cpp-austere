#ifndef ca_primitives_math_lround_hpp
#define ca_primitives_math_lround_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LROUND -------------------------------------------------------------

	namespace math {

		/* @DOC round as a 64-bit integer; -2^63 when out of range or NaN. */
		[[nodiscard]] inline auto lround(const ca::f32 x) noexcept -> ca::i64 {
			return ca::math::impl::lround(x);
		}

		[[nodiscard]] inline auto lround(const ca::f64 x) noexcept -> ca::i64 {
			return ca::math::impl::lround(x);
		}

		[[nodiscard]] inline auto lround(const long double x) noexcept -> ca::i64 {
			return ca::math::impl::lround(x);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_lround_hpp
