// expect: exit 0
// link: both
// The constants, sign and maximum functions, interpolation and angles of ca::math, and ca::clamp:
// at compile time, and at run time for those over the exact functions.
#include "ca/limits.hpp"
#include "ca/math.hpp"
#include "ca/numeric.hpp"

namespace m = ca::math;

static_assert(m::pi<double> == 0x1.921fb54442d18p+1 && m::pi<float> == 0x1.921fb6p+1F && m::tau<double> == 2.0 * m::pi<double>);
static_assert(m::e<double> == 0x1.5bf0a8b145769p+1 && m::sqrt2<double> == 0x1.6a09e667f3bcdp+0);
static_assert(m::ln2<double> == 0x1.62e42fefa39efp-1 && m::ln10<double> == 0x1.26bb1bbb55516p+1);
static_assert(m::pi<long double> == 0xc.90fdaa22168c235p-2L);

static_assert(ca::clamp(5, 0, 3) == 3 && ca::clamp(-1, 0, 3) == 0 && ca::clamp(2, 0, 3) == 2);

template <typename T>
[[nodiscard]] constexpr auto check(void) noexcept -> bool {

	constexpr T nan = ca::limits<T>::quiet_nan();
	constexpr T inf = ca::limits<T>::infinity();
	constexpr T zero{0};
	if (m::fabs(T{-3}) != T{3} || m::signbit(m::fabs(-zero)) || m::signbit(m::fabs(m::copysign(nan, T{-1}))) || m::fabs(-inf) != inf)
		return false;
	if (m::copysign(T{3}, -zero) != T{-3} || m::copysign(T{-3}, T{1}) != T{3} || !m::signbit(m::copysign(zero, T{-1})))
		return false;
	if (m::fmaximum(T{1}, T{2}) != T{2} || !m::isnan(m::fmaximum(nan, T{1})) || !m::isnan(m::fmaximum(T{1}, nan))
	 || m::signbit(m::fmaximum(-zero, zero)) || m::signbit(m::fmaximum(zero, -zero)) || !m::signbit(m::fmaximum(-zero, -zero)))
		return false;
	if (m::fminimum(T{1}, T{2}) != T{1} || !m::isnan(m::fminimum(nan, T{1})) || !m::isnan(m::fminimum(T{1}, nan))
	 || !m::signbit(m::fminimum(-zero, zero)) || !m::signbit(m::fminimum(zero, -zero)) || m::signbit(m::fminimum(zero, zero)))
		return false;
	if (m::fmaximum_num(nan, T{1}) != T{1} || m::fmaximum_num(T{1}, nan) != T{1} || !m::isnan(m::fmaximum_num(nan, nan))
	 || m::fminimum_num(nan, -inf) != -inf || m::fminimum_num(T{2}, T{1}) != T{1} || !m::signbit(m::fminimum_num(zero, -zero)))
		return false;
	if (m::sign(T{-7}) != T{-1} || m::sign(inf) != T{1} || !m::signbit(m::sign(-zero)) || !m::isnan(m::sign(nan)))
		return false;
	if (m::lerp(T{2}, T{4}, T{0.5}) != T{3} || m::lerp(T{-1}, T{3}, T{0.25}) != zero || m::lerp(T{2}, T{4}, T{2}) != T{6}
	 || m::lerp(T{1e30F}, T{1}, T{1}) != T{1} || m::lerp(T{4}, T{4}, T{0.3F}) != T{4})
		return false;
	if (m::inverse_lerp(T{2}, T{4}, T{3}) != T{0.5} || m::remap(T{5}, zero, T{10}, T{100}, T{200}) != T{150})
		return false;
	if (m::smoothstep(zero, T{2}, T{1}) != T{0.5} || m::smoothstep(zero, T{2}, T{-1}) != zero || m::smoothstep(zero, T{2}, T{9}) != T{1}
	 || m::smoothstep(T{2}, zero, T{0.5}) != T{0.84375})
		return false;
	if (m::degrees(m::pi<T>) != T{180} || !m::isclose(m::radians(T{90}), m::pi<T> / T{2}) || m::radians(zero) != zero)
		return false;
	return m::isclose(T{1}, T{1} + ca::limits<T>::epsilon()) && !m::isclose(T{1}, T{1.001F}) && m::isclose(T{1}, T{1.001F}, T{0.01F})
	    && !m::isclose(zero, T{1e-20F}) && m::isclose(zero, T{1e-20F}, zero, T{1e-10F})
	    && m::isclose(inf, inf) && !m::isclose(inf, -inf) && !m::isclose(inf, T{1}) && !m::isclose(nan, nan);
}

static_assert(check<float>() && check<double>() && check<long double>());

#if ca_math_exact_available()

template <typename T>
[[nodiscard]] static auto check_exact(void) noexcept -> bool {

	constexpr T inf = ca::limits<T>::infinity();
	const T tiny = m::nextup(T{0});
	if (!(tiny > T{0}) || m::nextdown(tiny) != T{0} || m::nextdown(T{0}) != -tiny || !m::signbit(m::nextup(-tiny)))
		return false;
	if (m::nextup(T{1}) != T{1} + ca::limits<T>::epsilon() || m::nextup(ca::limits<T>::max()) != inf || m::nextup(inf) != inf
	 || m::nextup(-inf) != ca::limits<T>::lowest() || m::nextdown(inf) != ca::limits<T>::max())
		return false;
	if (m::fract(T{2.75}) != T{0.75} || m::fract(T{-0.25}) != T{0.75} || m::fract(T{3}) != T{0}
	 || m::fract(-tiny) != m::nextdown(T{1}) || !m::isnan(m::fract(inf)))
		return false;
	return m::wrap(T{-1}, T{0}, T{360}) == T{359} && m::wrap(T{360}, T{0}, T{360}) == T{0} && m::wrap(T{725}, T{0}, T{360}) == T{5}
	    && m::wrap(T{190}, T{-180}, T{180}) == T{-170} && m::wrap(T{-180}, T{-180}, T{180}) == T{-180}
	    && m::wrap(-tiny, T{0}, T{1}) == T{0} && m::isnan(m::wrap(inf, T{0}, T{1})) && m::isnan(m::wrap(T{1}, T{0}, T{0}));
}

#endif

auto main(void) -> int {
	if (!check<float>() || !check<double>() || !check<long double>())
		return 1;
#if ca_math_exact_available()
	if (!check_exact<float>())
		return 2;
	if (!check_exact<double>())
		return 3;
	if (!check_exact<long double>())
		return 4;
#endif
	return 0;
}
