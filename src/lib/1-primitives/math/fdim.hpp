#ifndef ca_primitives_math_fdim_hpp
#define ca_primitives_math_fdim_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FDIM ---------------------------------------------------------------

	namespace math {

		/* @DOC x - y when x is above y, else +0. */
		[[nodiscard]] inline auto fdim(const ca::f32 x, const ca::f32 y) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::fdim(x, y, ignored);
		}

		[[nodiscard]] inline auto fdim(const ca::f64 x, const ca::f64 y) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::fdim(x, y, ignored);
		}

		[[nodiscard]] inline auto fdim(const long double x, const long double y) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::fdim(x, y, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_fdim_hpp
