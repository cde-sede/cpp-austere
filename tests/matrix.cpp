// expect: exit 0
// link: both
#include "ca/format.hpp"
#include "ca/io.hpp"
#include "ca/limits.hpp"
#include "ca/math.hpp"
#include "ca/matrix.hpp"
#include "ca/traits.hpp"

using m22 = ca::matrix<double, 2, 2>;
using m33 = ca::matrix<double, 3, 3>;
using m44 = ca::matrix<double, 4, 4>;
using v2  = ca::vector<double, 2>;
using v3  = ca::vector<double, 3>;

static_assert(sizeof(ca::matrix<float, 4, 4>) == 64U && alignof(ca::matrix<float, 4, 4>) == alignof(float));
static_assert(ca::is_trivially_copyable<m44> && ca::is_same<ca::vector<float, 3>, ca::matrix<float, 3, 1>>);

template <typename A, typename B>
concept multiplies = requires (const A& a, const B& b) { a * b; };

static_assert(multiplies<ca::matrix<int, 2, 3>, ca::matrix<int, 3, 4>> && !multiplies<ca::matrix<int, 2, 3>, ca::matrix<int, 2, 3>>);

constexpr auto shapes(void) noexcept -> bool {

	constexpr ca::matrix<int, 2, 3> a{1, 2, 3, 4, 5, 6};
	const ca::matrix<int, 3, 2> b{7, 8, 9, 10, 11, 12};
	if (a[0, 2] != 3 || a[1, 0] != 4 || a.data()[1] != 4 || a.get(2U, 0U) || a.get(0U, 3U) || a.get(1U, 2U).value_or(0) != 6)
		return false;
	if (a * b != ca::matrix<int, 2, 2>{58, 64, 139, 154} || a.transposed() != ca::matrix<int, 3, 2>{1, 4, 2, 5, 3, 6})
		return false;
	if (a.row(1U) != ca::matrix<int, 1, 3>{4, 5, 6} || a.column(1U) != ca::vector<int, 2>{2, 5} || a.row(1U)[2] != 6)
		return false;
	ca::matrix<int, 2, 2> c{1, 2, 3, 4};
	c *= c;
	c[0, 0] += 1;
	return c == ca::matrix<int, 2, 2>{8, 10, 15, 22} && c.trace() == 30 && (2 * c - c) == c && (c + c) == c * 2 && (-c + c) == c * 0
	    && c.hadamard(c)[1, 1] == 484 && c.identity() * c == c && ca::matrix<int, 1, 2>::filled(3) == ca::matrix<int, 1, 2>{3, 3}
	    && ca::vector<ca::u8, 2>{200, 1} + ca::vector<ca::u8, 2>{100, 1} == ca::vector<ca::u8, 2>{44, 2};
}

static_assert(shapes());

constexpr auto orders(void) noexcept -> bool {

	using rows23 = ca::matrix<double, 2, 3, ca::matrix_order::row_major>;
	using rows33 = ca::matrix<double, 3, 3, ca::matrix_order::row_major>;
	const rows23 a{1, 2, 3, 4, 5, 6};
	const ca::matrix<double, 2, 3> b{a};
	if (a.data()[1] != 2.0 || b.data()[1] != 4.0 || a[1, 0] != 4.0 || b != ca::matrix<double, 2, 3>{1, 2, 3, 4, 5, 6} || rows23{b} != a)
		return false;
	if (a.row(1U) != b.row(1U) || a.column(2U) != b.column(2U) || ca::matrix<double, 3, 2>{a.transposed()} != b.transposed())
		return false;
	const m33 c{0, 2, 1, 1, 1, 0, 3, 0, 1};
	const rows33 d{c};
	const v3 v{7, 3, 6};
	if (rows23{b * c} != a * d || a * c != a * d || b * d != b * c || d * v != c * v)
		return false;
	const auto inverse = d.inverse();
	const auto x = d.solve(v);
	const auto y = c.solve(rows33::identity());
	return inverse && (d * *inverse).isclose(rows33::identity()) && x && x->isclose(v3{1, 2, 3}) && y && y->isclose(*inverse)
	    && ca::math::isclose(d.determinant(), -5.0);
}

static_assert(orders());

constexpr auto wide_orders(void) noexcept -> bool {

	ca::matrix<int, 4, 5> a{};
	ca::matrix<int, 5, 6> b{};
	for (ca::usz r = 0U; r < 5U; ++r)
		for (ca::usz c = 0U; c < 6U; ++c) {
			if (r < 4U && c < 5U)
				a[r, c] = static_cast<int>(r * 7U + c * c) - 9;
			b[r, c] = static_cast<int>(r * r + c * 5U) - 11;
		}
	const ca::matrix<int, 4, 5, ca::matrix_order::row_major> e{a};
	const ca::matrix<int, 5, 6, ca::matrix_order::row_major> f{b};
	const ca::matrix<int, 4, 6> product = a * b;
	for (ca::usz r = 0U; r < 4U; ++r)
		for (ca::usz c = 0U; c < 6U; ++c)
			if (product[r, c] != a.row(r).transposed().dot(b.column(c)))
				return false;
	return a * f == product && ca::matrix<int, 4, 6>{e * f} == product && ca::matrix<int, 4, 6>{e * b} == product;
}

static_assert(wide_orders());

constexpr auto linear(void) noexcept -> bool {

	const m33 a{0, 2, 1, 1, 1, 0, 3, 0, 1};
	const auto inverse = a.inverse();
	const auto x = a.solve(v3{7, 3, 6});
	if (!inverse || !(a * *inverse).isclose(m33::identity()) || !(*inverse * a).isclose(m33::identity()) || !x || !x->isclose(v3{1, 2, 3}))
		return false;
	if (!ca::math::isclose(a.determinant(), -5.0) || m33::identity().determinant() != 1.0 || m22{0, 1, 1, 0}.determinant() != -1.0)
		return false;
	const m22 singular{1, 2, 2, 4};
	if (singular.determinant() != 0.0 || singular.inverse() || singular.solve(v2{1, 2}) || m22{}.inverse())
		return false;
	const auto small = ca::matrix<float, 4, 4>::identity() * 1e-20F;
	const auto large = small.inverse();
	return large && large->isclose(ca::matrix<float, 4, 4>::identity() * 1e20F)
	    && v3{1, 0, 0}.cross(v3{0, 1, 0}) == v3{0, 0, 1} && v3{1, 2, 3}.dot(v3{4, 5, 6}) == 32.0;
}

static_assert(linear());

static_assert([] {
	const auto box = ca::transform::orthographic(0.0, 4.0, 0.0, 2.0, 1.0, 5.0);
	const auto gl = ca::transform::orthographic<ca::transform::clip_space::opengl>(0.0, 4.0, 0.0, 2.0, 1.0, 5.0);
	const auto vk = ca::transform::orthographic<ca::transform::clip_space::vulkan>(0.0, 4.0, 0.0, 2.0, 1.0, 5.0);
	return box && gl && vk && ca::transform::point(*box, v3{0, 0, -1}) == v3{-1, -1, 0} && ca::transform::point(*box, v3{4, 2, -5}) == v3{1, 1, 1}
	    && ca::transform::point(*gl, v3{0, 0, -1}) == v3{-1, -1, -1}
	    && ca::transform::point(*vk, v3{4, 2, -5}) == v3{1, -1, 1}
	    && !ca::transform::orthographic(1.0, 1.0, 0.0, 2.0, 1.0, 5.0);
}());

static auto not_finite(void) noexcept -> bool {

	const double nan = ca::limits<double>::quiet_nan();
	return !m22{nan, 0, 0, 1}.inverse() && !m22{1, 0, nan, 1}.inverse() && ca::math::isnan(m22{nan, 0, 0, 1}.determinant())
	 && ca::math::isnan(m22{1, 1, nan, 1}.determinant()) && !m22{1e-320, 0, 0, 1}.inverse();
}

static auto text(void) noexcept -> bool {

	char buffer[96];
	ca::io::memory_writer m{buffer};
	auto written = ca::format_to(m, "{} {} {}", m22{1, 2.5, -3, 4}, v3{1, 2, 3}, ca::matrix<int, 1, 2>{8, 9});
	return written && m.view() == ca::sv::str{"[[1, 2.5], [-3, 4]] [1, 2, 3] [8, 9]"};
}

#if ca_math_available()

static auto transforms(void) noexcept -> int {

	const v3 x{1, 0, 0};
	const v3 y{0, 1, 0};
	const v3 z{0, 0, 1};
	if (v3{2, 3, 6}.length() != 7.0 || v3{}.normalized() || v3{1e200, 0, 0}.normalized())
		return 1;
	const auto unit = v2{3, 4}.normalized();
	if (!unit || !unit->isclose(v2{0.6, 0.8}))
		return 2;
	const auto turn = ca::transform::rotation(v3{0, 0, 5}, ca::math::pi<double> / 2.0);
	if (!turn || !ca::transform::point(*turn, x).isclose(y) || !ca::transform::direction(*turn, y).isclose(-x) || ca::transform::rotation(v3{}, 1.0))
		return 3;
	const auto skew = ca::transform::rotation(v3{1, -2, 3}, 0.7);
	if (!skew || !(*skew * skew->transposed()).isclose(m44::identity()) || !ca::math::isclose(skew->determinant(), 1.0)
	 || !ca::transform::direction(*skew, v3{1, -2, 3}).isclose(v3{1, -2, 3}))
		return 4;
	const m44 placed = ca::transform::translation(v3{1, 2, 3}) * ca::transform::scaling(v3{2, 2, 2});
	if (ca::transform::point(placed, x) != v3{3, 2, 3} || ca::transform::direction(placed, x) != v3{2, 0, 0})
		return 5;
	const auto view = ca::transform::look_at(v3{5, 0, 0}, v3{}, y);
	if (!view || !ca::transform::point(*view, v3{}).isclose(v3{0, 0, -5}) || !ca::transform::direction(*view, z).isclose(-x)
	 || !ca::transform::direction(*view, y).isclose(y))
		return 6;
	if (ca::transform::look_at(x, x, y) || ca::transform::look_at(y, v3{}, y))
		return 7;
	const auto lens = ca::transform::perspective(ca::math::pi<double> / 2.0, 2.0, 1.0, 10.0);
	if (!lens || !ca::transform::point(*lens, v3{2, 1, -1}).isclose(v3{1, 1, 0}) || !ca::transform::point(*lens, v3{0, 0, -10}).isclose(v3{0, 0, 1}))
		return 8;
	const auto gl = ca::transform::perspective<ca::transform::clip_space::opengl>(ca::math::pi<double> / 2.0, 2.0, 1.0, 10.0);
	const auto vk = ca::transform::perspective<ca::transform::clip_space::vulkan>(ca::math::pi<double> / 2.0, 2.0, 1.0, 10.0);
	if (!gl || !ca::transform::point(*gl, v3{2, 1, -1}).isclose(v3{1, 1, -1}) || !ca::transform::point(*gl, v3{0, 0, -10}).isclose(v3{0, 0, 1})
	 || !vk || !ca::transform::point(*vk, v3{2, 1, -1}).isclose(v3{1, -1, 0}) || !ca::transform::point(*vk, v3{0, 0, -10}).isclose(v3{0, 0, 1}))
		return 10;
	return ca::transform::perspective(0.0, 1.0, 1.0, 2.0) || ca::transform::perspective(1.0, 1.0, 2.0, 1.0)
	    || ca::transform::perspective(1.0, 1.0, 1.0, ca::limits<double>::infinity()) ? 9 : 0;
}

#endif

auto main(void) -> int {
	if (!shapes() || !orders() || !wide_orders() || !linear() || !not_finite())
		return 20;
	if (!text())
		return 21;
#if ca_math_available()
	return transforms();
#else
	return 0;
#endif
}
