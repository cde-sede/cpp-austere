/* @DOC The elementary functions on balls, at n limbs, from which every correctly rounded
   function is built: exp, expm1, log, log1p, atan, sin and cos of a reduced argument, and the
   reduction of an exact number by pi / 2. Each result is a ball holding the exact value, its
   radius covering the operands', every truncation and each series' remainder. */
#ifndef ca_primitives_math_impl_elementary_hpp
#define ca_primitives_math_impl_elementary_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/math/impl/ball.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ELEMENTARY ---------------------------------------------------------

	namespace math::impl {

		/* @DOC 1, exact. */
		[[nodiscard]] auto one(int n) noexcept -> ca::math::impl::ball;

		/* @DOC a k, k signed. */
		[[nodiscard]] auto mul_signed(const ca::math::impl::ball& a, ca::i64 k, int n) noexcept -> ca::math::impl::ball;

		/* @DOC e^x, |x| below 2^15. */
		[[nodiscard]] auto exp(const ca::math::impl::ball& x, int n) noexcept -> ca::math::impl::ball;

		/* @DOC e^x - 1, |x| below 2^15, its relative error kept for small x. */
		[[nodiscard]] auto expm1(const ca::math::impl::ball& x, int n) noexcept -> ca::math::impl::ball;

		/* @DOC ln x, x positive. */
		[[nodiscard]] auto log(const ca::math::impl::ball& x, int n) noexcept -> ca::math::impl::ball;

		/* @DOC ln(1 + x), x above -1, its relative error kept for small x. */
		[[nodiscard]] auto log1p(const ca::math::impl::ball& x, int n) noexcept -> ca::math::impl::ball;

		/* @DOC atan x. */
		[[nodiscard]] auto atan(const ca::math::impl::ball& x, int n) noexcept -> ca::math::impl::ball;

		/* @DOC atan(y / x) in (-pi, pi], the quadrant from the signs; not both zero. */
		[[nodiscard]] auto atan2(const ca::math::impl::ball& y, const ca::math::impl::ball& x, int n) noexcept -> ca::math::impl::ball;

		/* @DOC sin r and cos r, |r| at most 1. */
		[[nodiscard]] auto sin_reduced(const ca::math::impl::ball& r, int n) noexcept -> ca::math::impl::ball;
		[[nodiscard]] auto cos_reduced(const ca::math::impl::ball& r, int n) noexcept -> ca::math::impl::ball;

		/* @DOC x = (-1)^negative m 2^e as q pi / 2 + r, |r| at most pi / 4 (slightly more within the
		   radius); q mod 4 in quadrant. */
		[[nodiscard]] auto reduce_half_pi(ca::u64 m, ca::i64 e, bool negative, int n, int& quadrant) noexcept -> ca::math::impl::ball;

	} // namespace math::impl

} // namespace ca

#endif // ca_primitives_math_impl_elementary_hpp
