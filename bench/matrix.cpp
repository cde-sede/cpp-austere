// Benchmarks for ca::matrix. std has no matrix; -DUSE_STD runs the same cases on what a program
// writes without one: row-major arrays, the three nested loops, the inverse by cofactors.
//
// variant: column-major
// variant: row-major -DROW_MAJOR

#include "measure.hpp"

#ifdef USE_STD

template <typename T, int R, int C>
struct mat {
	T v[R][C];
};

template <typename T, int R, int N, int C>
static inline auto product(const mat<T, R, N>& a, const mat<T, N, C>& b) -> mat<T, R, C> {
	mat<T, R, C> out;
	for (int r = 0; r < R; ++r)
		for (int c = 0; c < C; ++c) {
			T sum = 0;
			for (int k = 0; k < N; ++k)
				sum += a.v[r][k] * b.v[k][c];
			out.v[r][c] = sum;
		}
	return out;
}

template <typename T, int R, int C>
static inline auto at(mat<T, R, C>& m, const int r, const int c) -> T& { return m.v[r][c]; }

template <typename T>
static inline auto inverse(const mat<T, 4, 4>& m) -> mat<T, 4, 4> {
	const auto& a = m.v;
	const T s0 = a[0][0] * a[1][1] - a[1][0] * a[0][1];
	const T s1 = a[0][0] * a[1][2] - a[1][0] * a[0][2];
	const T s2 = a[0][0] * a[1][3] - a[1][0] * a[0][3];
	const T s3 = a[0][1] * a[1][2] - a[1][1] * a[0][2];
	const T s4 = a[0][1] * a[1][3] - a[1][1] * a[0][3];
	const T s5 = a[0][2] * a[1][3] - a[1][2] * a[0][3];
	const T c5 = a[2][2] * a[3][3] - a[3][2] * a[2][3];
	const T c4 = a[2][1] * a[3][3] - a[3][1] * a[2][3];
	const T c3 = a[2][1] * a[3][2] - a[3][1] * a[2][2];
	const T c2 = a[2][0] * a[3][3] - a[3][0] * a[2][3];
	const T c1 = a[2][0] * a[3][2] - a[3][0] * a[2][2];
	const T c0 = a[2][0] * a[3][1] - a[3][0] * a[2][1];
	const T d = 1 / (s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0);
	return {{
		{(a[1][1] * c5 - a[1][2] * c4 + a[1][3] * c3) * d, (-a[0][1] * c5 + a[0][2] * c4 - a[0][3] * c3) * d, (a[3][1] * s5 - a[3][2] * s4 + a[3][3] * s3) * d, (-a[2][1] * s5 + a[2][2] * s4 - a[2][3] * s3) * d},
		{(-a[1][0] * c5 + a[1][2] * c2 - a[1][3] * c1) * d, (a[0][0] * c5 - a[0][2] * c2 + a[0][3] * c1) * d, (-a[3][0] * s5 + a[3][2] * s2 - a[3][3] * s1) * d, (a[2][0] * s5 - a[2][2] * s2 + a[2][3] * s1) * d},
		{(a[1][0] * c4 - a[1][1] * c2 + a[1][3] * c0) * d, (-a[0][0] * c4 + a[0][1] * c2 - a[0][3] * c0) * d, (a[3][0] * s4 - a[3][1] * s2 + a[3][3] * s0) * d, (-a[2][0] * s4 + a[2][1] * s2 - a[2][3] * s0) * d},
		{(-a[1][0] * c3 + a[1][1] * c1 - a[1][2] * c0) * d, (a[0][0] * c3 - a[0][1] * c1 + a[0][2] * c0) * d, (-a[3][0] * s3 + a[3][1] * s1 - a[3][2] * s0) * d, (a[2][0] * s3 - a[2][1] * s1 + a[2][2] * s0) * d}
	}};
}

#else
#include "5-collections/matrix/matrix.hpp"

#ifdef ROW_MAJOR
static constexpr ca::matrix_order ORDER = ca::matrix_order::row_major;
#else
static constexpr ca::matrix_order ORDER = ca::matrix_order::column_major;
#endif

template <typename T, int R, int C>
using mat = ca::matrix<T, R, C, ORDER>;

template <typename T, ca::usz R, ca::usz N, ca::usz C>
static inline auto product(const ca::matrix<T, R, N, ORDER>& a, const ca::matrix<T, N, C, ORDER>& b) -> ca::matrix<T, R, C, ORDER> { return a * b; }

template <typename T, ca::usz R, ca::usz C>
static inline auto at(ca::matrix<T, R, C, ORDER>& m, const int r, const int c) -> T& { return m[static_cast<ca::usz>(r), static_cast<ca::usz>(c)]; }

template <typename T>
static inline auto inverse(const ca::matrix<T, 4, 4, ORDER>& m) -> ca::matrix<T, 4, 4, ORDER> {
	auto found = m.inverse();
	if (!found)
		__builtin_trap();
	return *found;
}
#endif


// -- CASES ------------------------------------------------------------------

static const int N = 1000000;

template <typename M>
static auto fill(M& m, const int rows, const int columns, const int seed) -> void {
	for (int r = 0; r < rows; ++r)
		for (int c = 0; c < columns; ++c)
			at(m, r, c) = static_cast<decltype(+at(m, 0, 0))>((r * 7 + c * 3 + seed) % 11) / 8 + (r == c ? 2 : 0);
}

template <typename T, int R, int K, int C>
NI static auto multiply(void) -> void {
	static mat<T, R, K> a[16];
	static mat<T, K, C> b[16];
	static mat<T, R, C> out[16];
	for (int i = 0; i < 16; ++i) {
		fill(a[i], R, K, i);
		fill(b[i], K, C, i + 5);
	}
	for (int i = 0; i < N; ++i) {
		out[i & 15] = product(a[i & 15], b[(i * 3) & 15]);
		__asm__ volatile("" : : : "memory");
	}
	sink = static_cast<uint64_t>(at(out[3], 0, 0));
}

template <typename T>
NI static auto invert(void) -> void {
	static mat<T, 4, 4> a[16];
	static mat<T, 4, 4> out[16];
	for (int i = 0; i < 16; ++i)
		fill(a[i], 4, 4, i);
	for (int i = 0; i < N; ++i) {
		out[i & 15] = inverse(a[i & 15]);
		__asm__ volatile("" : : : "memory");
	}
	sink = static_cast<uint64_t>(at(out[3], 0, 0) != 0);
}


// -- MAIN -------------------------------------------------------------------

auto main(void) -> int {
	if (!open_counters())
		return 1;
	section("matrix");
	bench("1e6 products of 4x4 float", [] { multiply<float, 4, 4, 4>(); });
	bench("1e6 products 4x4 float by a column", [] { multiply<float, 4, 4, 1>(); });
	bench("1e6 products of 3x3 float", [] { multiply<float, 3, 3, 3>(); });
	bench("1e6 products of 4x4 double", [] { multiply<double, 4, 4, 4>(); });
	bench("1e6 products of 8x8 double", [] { multiply<double, 8, 8, 8>(); });
	bench("1e6 inverses of 4x4 float", "against cofactors: no pivoting, no check", [] { invert<float>(); });
	return 0;
}
