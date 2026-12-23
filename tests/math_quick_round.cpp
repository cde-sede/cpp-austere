// expect: exit 0
// link: libc
// The fast tier's rounding test never decides wrongly: quick balls built on and around the
// rounding boundaries of each format (midpoints and representable numbers, moved by tiny
// offsets, with tiny radii), in every rounding direction. When the quick test decides, both
// ends of the ball, summed exactly on multiprecision balls, round to the same result.
#include "1-primitives/math/impl/quick.hpp"

extern "C" auto printf(const char* format, ...) -> int;

namespace {

	struct generator final {
			unsigned long long _state;

			auto next(void) -> unsigned long long {
				_state ^= _state << 13U;
				_state ^= _state >> 7U;
				_state ^= _state << 17U;
				return _state;
			}

			auto below(const int n) -> int {
				return static_cast<int>(next() % static_cast<unsigned long long>(n));
			}
	};

	auto same(const ca::math::impl::rounded& a, const ca::math::impl::rounded& b) -> bool {
		return a._significand == b._significand && a._exponent == b._exponent && a._negative == b._negative && a._infinite == b._infinite;
	}

	auto exact_sum(const double a, const double b, const double c, ca::math::impl::ball& out) -> bool {

		constexpr int N = 8;
		const auto of = [](const double v) {
			if (v == 0.0)
				return ca::math::impl::zero();
			const unsigned long long bits = __builtin_bit_cast(unsigned long long, v);
			const int field = static_cast<int>(bits >> 52U & 0x7FFU);
			const unsigned long long fraction = bits & ((1ULL << 52U) - 1U);
			const unsigned long long m = field == 0 ? fraction : fraction | 1ULL << 52U;
			const long long e = (field == 0 ? 1 : field) - 1075;
			return ca::math::impl::exact(m, e, v < 0.0, N);
		};
		out = ca::math::impl::add(ca::math::impl::add(of(a), of(b), N), of(c), N);
		return out._rad._m == 0U;
	}

} // namespace

auto main(void) -> int {

	const ca::math::impl::format formats[3] = {ca::math::impl::BINARY32, ca::math::impl::BINARY64, ca::math::impl::EXTENDED};
	generator g{0x9E3779B97F4A7C15ULL};
	long decided = 0;
	long wrong = 0;
	for (const ca::math::impl::format f : formats) {
		for (int m = 0; m < 4; ++m) {
			const auto mode = static_cast<ca::math::impl::rounding>(m);
			for (int i = 0; i < 400000; ++i) {
				const int p = f._precision;
				const int width = p + 1 - g.below(3);
				using wide = ca::math::impl::wide;
				wide big = (static_cast<wide>(g.next()) << 64U | g.next()) >> (128 - width);
				big |= static_cast<wide>(1) << (width - 1);
				const int k = g.below(80) - 40 - width;
				const unsigned long long high = static_cast<unsigned long long>(big >> 12U);
				const unsigned long long low = static_cast<unsigned long long>(big & 0xFFFU);
				const double h = __builtin_ldexp(static_cast<double>(high), k + 12);
				const double l = __builtin_ldexp(static_cast<double>(low), k);
				const double hi = h + l;
				double lo = l - (hi - h);
				const int shape = g.below(4);
				const int top = k + width;
				if (shape >= 1)
					lo += __builtin_ldexp(static_cast<double>(g.next() >> 11U) * 0x1p-53, top - p - 2 - g.below(60)) * (g.below(2) == 0 ? 1.0 : -1.0);
				const double rad = shape == 3 ? 0.0 : __builtin_ldexp(static_cast<double>(g.next() >> 11U) * 0x1p-53, top - p - 4 - g.below(60));
				const bool negative = g.below(2) == 0;
				const ca::math::impl::quick q = {negative ? -hi : hi, negative ? -lo : lo, rad, true};
				ca::math::impl::rounded out{};
				if (!ca::math::impl::round(q, ca::math::impl::fast{}, f, mode, out))
					continue;
				++decided;
				ca::math::impl::ball low_end{};
				ca::math::impl::ball high_end{};
				if (!exact_sum(q._hi, q._lo, -rad, low_end) || !exact_sum(q._hi, q._lo, rad, high_end))
					continue;
				ca::math::impl::rounded a{};
				ca::math::impl::rounded b{};
				const bool ra = ca::math::impl::round(low_end, 8, f, mode, a);
				const bool rb = ca::math::impl::round(high_end, 8, f, mode, b);
				if (!ra || !rb || !same(a, out) || !same(b, out)) {
					if (++wrong <= 10)
						printf("precision %d mode %d: %a + %a +- %a decided %llx 2^%lld, ends %llx 2^%lld and %llx 2^%lld\n", p, m, q._hi, q._lo, rad,
						static_cast<unsigned long long>(out._significand), static_cast<long long>(out._exponent),
						static_cast<unsigned long long>(a._significand), static_cast<long long>(a._exponent),
						static_cast<unsigned long long>(b._significand), static_cast<long long>(b._exponent));
				}
			}
		}
	}
	printf("%ld decided, %ld wrong\n", decided, wrong);
	return wrong == 0 && decided > 1000000 ? 0 : 1;
}
