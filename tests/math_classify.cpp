// expect: exit 0
// link: both
// ca::math classification and quiet comparisons: every category and NaN kind for float, double
// and long double, at compile time and at run time (operands from volatiles, so the builtins
// run rather than fold).
#include "ca/limits.hpp"
#include "ca/math.hpp"

template <typename T>
struct operands final {
	T _one;
	T _qnan;
	T _snan;
	T _inf;
	T _tiny;
};

template <typename T>
[[nodiscard]] constexpr auto make_operands(void) noexcept -> operands<T> {
	return {T{1}, ca::limits<T>::quiet_nan(), ca::limits<T>::signaling_nan(), ca::limits<T>::infinity(), ca::limits<T>::min() / T{4}};
}

template <typename T>
[[nodiscard]] constexpr auto check(const operands<T> o) noexcept -> int {

	using limits = ca::limits<T>;
	const T one = o._one;
	const T zero = one - one;
	const T two = one + one;
	const T qnan = o._qnan;
	const T snan = o._snan;
	const T inf = o._inf;
	const T tiny = o._tiny;
	if (!ca::math::isnan(qnan) || !ca::math::isnan(snan) || ca::math::isnan(inf) || ca::math::isnan(one))
		return 1;
	if (!ca::math::issignaling(snan) || ca::math::issignaling(qnan) || ca::math::issignaling(zero))
		return 2;
	if (!ca::math::isinf(inf) || !ca::math::isinf(-inf) || ca::math::isinf(qnan) || ca::math::isinf(limits::max() * one))
		return 3;
	if (!ca::math::isfinite(limits::max() * one) || !ca::math::isfinite(-zero) || ca::math::isfinite(inf) || ca::math::isfinite(qnan))
		return 4;
	if (!ca::math::isnormal(limits::min() * one) || ca::math::isnormal(tiny) || ca::math::isnormal(zero) || ca::math::isnormal(inf))
		return 5;
	if (!ca::math::issubnormal(tiny) || !ca::math::issubnormal(-tiny) || ca::math::issubnormal(zero) || ca::math::issubnormal(limits::min() * one))
		return 6;
	if (!ca::math::iszero(zero) || !ca::math::iszero(-zero) || ca::math::iszero(tiny) || ca::math::iszero(qnan))
		return 7;
	if (!ca::math::signbit(-zero) || ca::math::signbit(zero) || !ca::math::signbit(-inf) || !ca::math::signbit(-qnan) || ca::math::signbit(qnan))
		return 8;
	using category = ca::math::fp_category;
	if (ca::math::fpclassify(qnan) != category::nan || ca::math::fpclassify(-inf) != category::infinite
	 || ca::math::fpclassify(-zero) != category::zero || ca::math::fpclassify(tiny) != category::subnormal
	 || ca::math::fpclassify(two) != category::normal)
		return 9;
	if (!ca::math::isgreater(two, one) || ca::math::isgreater(one, one) || ca::math::isgreater(qnan, one))
		return 10;
	if (!ca::math::isgreaterequal(one, one) || ca::math::isgreaterequal(zero, one) || ca::math::isgreaterequal(one, qnan))
		return 11;
	if (!ca::math::isless(-inf, zero) || ca::math::isless(one, one) || ca::math::isless(qnan, qnan))
		return 12;
	if (!ca::math::islessequal(one, one) || ca::math::islessequal(two, one) || ca::math::islessequal(qnan, one))
		return 13;
	if (!ca::math::islessgreater(one, two) || ca::math::islessgreater(zero, -zero) || ca::math::islessgreater(qnan, one))
		return 14;
	if (!ca::math::isunordered(qnan, one) || !ca::math::isunordered(one, snan) || ca::math::isunordered(inf, -inf))
		return 15;
	return 0;
}

static_assert(check(make_operands<float>()) == 0);
static_assert(check(make_operands<double>()) == 0);
static_assert(check(make_operands<long double>()) == 0);

static volatile operands<float> floats = make_operands<float>();
static volatile operands<double> doubles = make_operands<double>();
static volatile operands<long double> extendeds = make_operands<long double>();

template <typename T>
[[nodiscard]] static auto load(const volatile operands<T>& v) noexcept -> operands<T> {
	return {v._one, v._qnan, v._snan, v._inf, v._tiny};
}

auto main(void) -> int {
	if (const int code = check(load(floats)); code != 0)
		return code;
	if (const int code = check(load(doubles)); code != 0)
		return 20 + code;
	if (const int code = check(load(extendeds)); code != 0)
		return 40 + code;
	return 0;
}
