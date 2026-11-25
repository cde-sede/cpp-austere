// expect: exit 0
// link: libc
// ca's correctly rounded math against MPFR (libmpfr.so.6, dlopen'd), for float, double and long
// double in each of the 4 rounding modes: special operands, values near the edges of each
// function's domain and range, and pseudo-random ones (random bits, moderate exponents, [-1, 1]).
// MPFR rounds at the format's precision within its exponent range, then subnormalizes: the
// correctly rounded result. Results must be equal bit for bit, NaNs only as NaNs. One deliberate
// difference: rsqrt(-0) is -inf, as C23 says, where MPFR follows IEEE 754 rSqrt (+inf).
#include "1-primitives/bit/bit_cast.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/math/impl/functions.hpp"

extern "C" auto dlopen(const char* file, int mode) noexcept -> void*;
extern "C" auto dlsym(void* handle, const char* name) noexcept -> void*;
extern "C" auto printf(const char* format, ...) noexcept -> int;
extern "C" auto getenv(const char* name) noexcept -> char*;
extern "C" auto atoi(const char* text) noexcept -> int;
extern "C" auto strcmp(const char* a, const char* b) noexcept -> int;

using status = ca::math::impl::status;

struct extended final {
	ca::u64 _significand;
	ca::u16 _sign_exponent;
	ca::u16 _padding[3];
};

struct mpfr final {
	long _precision;
	int _sign;
	long _exponent;
	void* _limbs;
};

using mpfr_unary = int (*)(mpfr*, const mpfr*, int);
using mpfr_binary = int (*)(mpfr*, const mpfr*, const mpfr*, int);
using mpfr_count = int (*)(mpfr*, const mpfr*, long, int);

static void* library = nullptr;
static int failures = 0;
static int reported = 0;
static ca::u64 state = 0x9E3779B97F4A7C15ULL;
static int samples = 120;
static const char* only = nullptr;

static void (*init2)(mpfr*, long);
static void (*clear)(mpfr*);
static int (*set_d)(mpfr*, double, int);
static int (*set_ld)(mpfr*, long double, int);
static int (*set_flt)(mpfr*, float, int);
static double (*get_d)(const mpfr*, int);
static long double (*get_ld)(const mpfr*, int);
static float (*get_flt)(const mpfr*, int);
static int (*set_emin)(long);
static int (*set_emax)(long);
static long (*get_emin)(void);
static long (*get_emax)(void);
static int (*subnormalize)(mpfr*, int, int);
static int (*check_range)(mpfr*, int, int);
static int (*mpfr_add)(mpfr*, const mpfr*, const mpfr*, int);
static int (*mpfr_pow)(mpfr*, const mpfr*, const mpfr*, int);
static int (*mpfr_pow_si)(mpfr*, const mpfr*, long, int);
static int (*mpfr_set_si_2exp)(mpfr*, long, long, int);
static int (*mpfr_cmp_si_2exp)(const mpfr*, long, long);

/* The reference of rootn, compoundn and pown. MPFR 4.2.1's rootn_si is wrong for large negative
   n (rootn_si(2, LONG_MIN) gives 1 to -inf, flagged exact) and compound_si misrounds ((1 + x)^-1
   at 64 bits toward zero for x = 1 - 2^-20): rootn of n = -2^k goes through pow with the exact
   exponent -2^-k, and compoundn through pow_si of 1 + x computed exactly, but for x < -1. */
static auto reference_count(const char* name, const mpfr_count theirs, mpfr* r, const mpfr* a, const long n, const int rnd) -> int {
	const unsigned long magnitude = n < 0 ? 0UL - static_cast<unsigned long>(n) : static_cast<unsigned long>(n);
	if (strcmp(name, "rootn") == 0 && n < 0 && magnitude > (1UL << 20U) && (magnitude & (magnitude - 1U)) == 0U && mpfr_cmp_si_2exp(a, 0, 0) > 0) {
		mpfr y{};
		init2(&y, 64);
		mpfr_set_si_2exp(&y, -1, -static_cast<long>(__builtin_ctzl(magnitude)), 0);
		const int t = mpfr_pow(r, a, &y, rnd);
		clear(&y);
		return t;
	}
	if (strcmp(name, "compoundn") == 0 && mpfr_cmp_si_2exp(a, -1, 0) >= 0) {
		mpfr one{};
		mpfr t{};
		init2(&one, 64);
		init2(&t, 17000);
		set_d(&one, 1.0, 0);
		mpfr_add(&t, a, &one, 0);
		const int result = mpfr_pow_si(r, &t, n, rnd);
		clear(&one);
		clear(&t);
		return result;
	}
	return theirs(r, a, n, rnd);
}

template <typename F>
static auto symbol(const char* name) -> F {
	void* p = dlsym(library, name);
	if (p == nullptr) {
		printf("missing %s\n", name);
		++failures;
	}
	return reinterpret_cast<F>(p);
}

static auto next(void) -> ca::u64 {
	state ^= state << 13U;
	state ^= state >> 7U;
	state ^= state << 17U;
	return state;
}

static auto set_rounding(const unsigned mode) -> void {
	unsigned control;
	asm volatile("stmxcsr %0" : "=m"(control));
	control = (control & ~0x6000U) | mode << 13U;
	asm volatile("ldmxcsr %0" : : "m"(control));
	ca::u16 word;
	asm volatile("fnstcw %0" : "=m"(word));
	word = static_cast<ca::u16>((word & ~0x0C00U) | mode << 10U);
	asm volatile("fldcw %0" : : "m"(word));
}

static constexpr int MPFR_MODE[4] = {0, 3, 2, 1};
static const char* const MODE_NAME[4] = {"nearest", "down", "up", "zero"};


// -- FORMATS ----------------------------------------------------------------

template <typename T>
struct format;

template <>
struct format<float> {
	static constexpr long PRECISION = 24;
	static constexpr long EMIN = -148;
	static constexpr long EMAX = 128;
	static constexpr const char* NAME = "float";
};

template <>
struct format<double> {
	static constexpr long PRECISION = 53;
	static constexpr long EMIN = -1073;
	static constexpr long EMAX = 1024;
	static constexpr const char* NAME = "double";
};

template <>
struct format<long double> {
	static constexpr long PRECISION = 64;
	static constexpr long EMIN = -16444;
	static constexpr long EMAX = 16384;
	static constexpr const char* NAME = "long double";
};

template <typename T>
static auto put(mpfr* x, const T v) -> void {
	if constexpr (sizeof(T) == 4U)
		set_flt(x, v, 0);
	else if constexpr (sizeof(T) == 8U)
		set_d(x, v, 0);
	else
		set_ld(x, v, 0);
}

template <typename T>
static auto take(const mpfr* x, const int rnd) -> T {
	if constexpr (sizeof(T) == 4U)
		return get_flt(x, rnd);
	else if constexpr (sizeof(T) == 8U)
		return get_d(x, rnd);
	else
		return get_ld(x, rnd);
}

template <typename T>
static auto bits(const T x) -> ca::u64 {
	if constexpr (sizeof(T) == 4U)
		return ca::bit_cast<ca::u32>(x);
	else if constexpr (sizeof(T) == 8U)
		return ca::bit_cast<ca::u64>(x);
	else {
		const extended e = ca::bit_cast<extended>(x);
		return e._significand;
	}
}

template <typename T>
static auto high(const T x) -> unsigned {
	if constexpr (sizeof(T) == 16U)
		return ca::bit_cast<extended>(x)._sign_exponent;
	else
		return 0U;
}

template <typename T>
static auto same(const T a, const T b) -> bool {
	if (a != a || b != b)
		return a != a && b != b;
	return bits(a) == bits(b) && high(a) == high(b);
}

template <typename T>
static auto random_bits(void) -> T {
	if constexpr (sizeof(T) == 4U)
		return ca::bit_cast<float>(static_cast<ca::u32>(next()));
	else if constexpr (sizeof(T) == 8U)
		return ca::bit_cast<double>(next());
	else {
		extended e{};
		e._sign_exponent = static_cast<ca::u16>(next());
		e._significand = next();
		if ((e._sign_exponent & 0x7FFFU) != 0U)
			e._significand |= 1ULL << 63U;
		else
			e._significand &= ~(1ULL << 63U);
		return ca::bit_cast<long double>(e);
	}
}

template <typename T>
static auto random_scaled(const int span) -> T {
	T m = static_cast<T>(next() >> 11U) * static_cast<T>(0x1p-53);
	if constexpr (sizeof(T) == 16U)
		m += static_cast<T>(next() >> 53U) * 0x1p-64L;
	int e = static_cast<int>(next() % static_cast<ca::u64>(2 * span + 1)) - span;
	T v = m;
	for (; e > 0; --e)
		v *= 2;
	for (; e < 0; ++e)
		v /= 2;
	return (next() & 1U) != 0U ? -v : v;
}

template <typename T>
static auto infinity(void) -> T {
	if constexpr (sizeof(T) == 4U)
		return __builtin_inff();
	else if constexpr (sizeof(T) == 8U)
		return __builtin_inf();
	else
		return __builtin_infl();
}

template <typename T>
static auto special(int i, bool& more) -> T {
	const T inf = infinity<T>();
	T values[] = {
		T{0}, -T{0}, inf, -inf, inf - inf, T{1}, T{-1}, T{2}, T{-2}, T{0.5}, T{-0.5}, T{0.25}, T{0.75}, T{-0.75}, T{1.5},
		T{-1.5}, T{2.5}, T{3}, T{4}, T{8}, T{9}, T{10}, T{16}, T{27}, T{100}, T{1000}, T{1e-5}, T{-1e-5},
		static_cast<T>(3.14159265358979323846L), static_cast<T>(1.57079632679489661923L), static_cast<T>(0.785398163397448309616L),
		static_cast<T>(-3.14159265358979323846L), T{0.1}, T{-0.1}, T{0.3}, T{0.9}, T{0.99}, T{-0.99}, T{1.0625}, T{0.9375},
		T{88}, T{89}, T{-104}, T{709}, T{710}, T{-745}, T{-746}, T{11356}, T{11357}, T{-11400}, T{-11500}, T{20000}, T{-20000},
		T{128}, T{-150}, T{1024}, T{-1075}, T{16384}, T{-16446}, T{22}, T{23}, T{30}, T{38}, T{-38}, T{308}, T{-308}, T{4932}, T{-4950},
		T{1e10}, T{1e22}, T{1e30}, T{-1e30}, static_cast<T>(1e300) * static_cast<T>(1e5), T{1e-30}, static_cast<T>(1e-300) * static_cast<T>(1e-10),
		static_cast<T>(__FLT_MIN__), static_cast<T>(__FLT_DENORM_MIN__), static_cast<T>(__FLT_MAX__), static_cast<T>(__DBL_MIN__),
		static_cast<T>(__DBL_DENORM_MIN__), static_cast<T>(__DBL_MAX__), static_cast<T>(__LDBL_MIN__), static_cast<T>(__LDBL_DENORM_MIN__),
		static_cast<T>(__LDBL_MAX__), -static_cast<T>(__FLT_DENORM_MIN__), -static_cast<T>(__DBL_MAX__), T{1} + T{0x1p-20},
		T{1} - T{0x1p-20}, T{0x1p-30}, T{-0x1p-30}, T{0x1p-60}, static_cast<T>(0x1p-200), static_cast<T>(0x1p100), static_cast<T>(0x1p200), T{-0x1p63},
		T{1e15}, T{1e16}, static_cast<T>(1e300), static_cast<T>(1.0e19L), static_cast<T>(0x1.8p1000L), static_cast<T>(0x1p16000L),
		static_cast<T>(-0x1p16000L), static_cast<T>(0x1p-16000L),
	};
	constexpr int count = sizeof(values) / sizeof(values[0]);
	more = i + 1 < count;
	return values[i];
}

template <typename T>
static auto operands(T* out) -> int {
	int count = 0;
	bool more = true;
	for (int i = 0; more && count < 4096; ++i) {
		const T v = special<T>(i, more);
		out[count++] = v;
	}
	for (int j = 0; j < samples; ++j) {
		switch (j % 4) {
			case 0:
				out[count++] = random_bits<T>();
				break;
			case 1:
				out[count++] = random_scaled<T>(12);
				break;
			case 2:
				out[count++] = random_scaled<T>(1);
				break;
			default:
				out[count++] = random_scaled<T>(64);
				break;
		}
	}
	return count;
}

template <typename T>
static auto print(const T x) -> void {
	if constexpr (sizeof(T) == 16U)
		printf("%La [%04x:%016llx]", x, high(x), static_cast<unsigned long long>(bits(x)));
	else
		printf("%a", static_cast<double>(x));
}

template <typename T>
static auto report(const char* name, const int mode, const T* args, const int arity, const long n, const T ours, const T theirs, const bool counted) -> void {
	++failures;
	if (++reported > 60)
		return;
	printf("%s %s %s (", name, format<T>::NAME, MODE_NAME[mode]);
	for (int i = 0; i < arity; ++i) {
		print(args[i]);
		printf(i + 1 < arity ? ", " : "");
	}
	if (counted)
		printf(", %ld", n);
	printf("): ca ");
	print(ours);
	printf(" mpfr ");
	print(theirs);
	printf("\n");
}

struct range_guard final {
	long _emin;
	long _emax;
};

template <typename T>
static auto narrow(void) -> range_guard {
	const range_guard g{get_emin(), get_emax()};
	set_emin(format<T>::EMIN);
	set_emax(format<T>::EMAX);
	return g;
}

static auto restore(const range_guard g) -> void {
	set_emin(g._emin);
	set_emax(g._emax);
}

template <typename T>
static auto finish(mpfr* r, int t, const int rnd) -> T {
	t = check_range(r, t, rnd);
	subnormalize(r, t, rnd);
	return take<T>(r, rnd);
}

template <typename T>
static auto selected(const char* name) -> bool {
	return only == nullptr || strcmp(only, name) == 0;
}

static int (*mpfr_lgamma)(mpfr*, int*, const mpfr*, int);

/* mpfr_lgamma without its sign, as a unary function. */
static auto lgamma_unary(mpfr* r, const mpfr* a, const int rnd) -> int {
	int sign = 0;
	return mpfr_lgamma(r, &sign, a, rnd);
}

template <typename T>
static auto unary(const char* name, const char* mpfr_name, T (*ours)(T, status&), const mpfr_unary given = nullptr) -> void {
	if (!selected<T>(name))
		return;
	const mpfr_unary theirs = given != nullptr ? given : symbol<mpfr_unary>(mpfr_name);
	if (theirs == nullptr)
		return;
	static T args[8192];
	const int count = operands(args);
	mpfr a{};
	mpfr r{};
	init2(&a, 64);
	init2(&r, format<T>::PRECISION);
	for (int mode = 0; mode < 4; ++mode) {
		for (int i = 0; i < count; ++i) {
			const range_guard g = narrow<T>();
			put(&a, args[i]);
			const T expected = finish<T>(&r, theirs(&r, &a, MPFR_MODE[mode]), MPFR_MODE[mode]);
			restore(g);
			set_rounding(static_cast<unsigned>(mode));
			status s = status::none;
			const T got = ours(args[i], s);
			set_rounding(0U);
			const bool rsqrt_zero = strcmp(name, "rsqrt") == 0 && args[i] == T{0} && got == -expected;
			if (!same(got, expected) && !rsqrt_zero)
				report(name, mode, &args[i], 1, 0, got, expected, false);
		}
	}
	clear(&a);
	clear(&r);
}

template <typename T>
static auto binary(const char* name, const char* mpfr_name, T (*ours)(T, T, status&)) -> void {
	if (!selected<T>(name))
		return;
	const mpfr_binary theirs = symbol<mpfr_binary>(mpfr_name);
	if (theirs == nullptr)
		return;
	static T args[8192];
	const int count = operands(args);
	mpfr a{};
	mpfr b{};
	mpfr r{};
	init2(&a, 64);
	init2(&b, 64);
	init2(&r, format<T>::PRECISION);
	const int pairs = count * 4;
	for (int mode = 0; mode < 4; ++mode) {
		for (int i = 0; i < pairs; ++i) {
			T pair[2];
			if (i < 40 * 40) {
				pair[0] = args[i / 40 * 3 % count];
				pair[1] = args[i % 40 * 3 % count];
			} else {
				pair[0] = args[next() % static_cast<ca::u64>(count)];
				pair[1] = args[next() % static_cast<ca::u64>(count)];
			}
			const range_guard g = narrow<T>();
			put(&a, pair[0]);
			put(&b, pair[1]);
			const T expected = finish<T>(&r, theirs(&r, &a, &b, MPFR_MODE[mode]), MPFR_MODE[mode]);
			restore(g);
			set_rounding(static_cast<unsigned>(mode));
			status s = status::none;
			const T got = ours(pair[0], pair[1], s);
			set_rounding(0U);
			if (!same(got, expected))
				report(name, mode, pair, 2, 0, got, expected, false);
		}
	}
	clear(&a);
	clear(&b);
	clear(&r);
}

template <typename T>
static auto counted(const char* name, const char* mpfr_name, T (*ours)(T, long long, status&)) -> void {
	if (!selected<T>(name))
		return;
	const mpfr_count theirs = symbol<mpfr_count>(mpfr_name);
	if (theirs == nullptr)
		return;
	static T args[8192];
	const int count = operands(args);
	static constexpr long COUNTS[] = {0, 1, -1, 2, -2, 3, -3, 4, 5, -5, 7, 10, -10, 17, 100, -100, 1023, 1L << 40, -(1L << 40), 9223372036854775807L, -9223372036854775807L - 1L};
	mpfr a{};
	mpfr r{};
	init2(&a, 64);
	init2(&r, format<T>::PRECISION);
	for (int mode = 0; mode < 4; ++mode) {
		for (int i = 0; i < count; ++i) {
			for (const long n : COUNTS) {
				const range_guard g = narrow<T>();
				put(&a, args[i]);
				const T expected = finish<T>(&r, reference_count(name, theirs, &r, &a, n, MPFR_MODE[mode]), MPFR_MODE[mode]);
				restore(g);
				set_rounding(static_cast<unsigned>(mode));
				status s = status::none;
				const T got = ours(args[i], n, s);
				set_rounding(0U);
				if (!same(got, expected))
					report(name, mode, &args[i], 1, n, got, expected, true);
			}
		}
	}
	clear(&a);
	clear(&r);
}

template <typename T>
static auto all(void) -> void {
	unary<T>("exp", "mpfr_exp", &ca::math::impl::exp<T>);
	unary<T>("exp2", "mpfr_exp2", &ca::math::impl::exp2<T>);
	unary<T>("exp10", "mpfr_exp10", &ca::math::impl::exp10<T>);
	unary<T>("expm1", "mpfr_expm1", &ca::math::impl::expm1<T>);
	unary<T>("exp2m1", "mpfr_exp2m1", &ca::math::impl::exp2m1<T>);
	unary<T>("exp10m1", "mpfr_exp10m1", &ca::math::impl::exp10m1<T>);
	unary<T>("log", "mpfr_log", &ca::math::impl::log<T>);
	unary<T>("log2", "mpfr_log2", &ca::math::impl::log2<T>);
	unary<T>("log10", "mpfr_log10", &ca::math::impl::log10<T>);
	unary<T>("log1p", "mpfr_log1p", &ca::math::impl::log1p<T>);
	unary<T>("log2p1", "mpfr_log2p1", &ca::math::impl::log2p1<T>);
	unary<T>("log10p1", "mpfr_log10p1", &ca::math::impl::log10p1<T>);
	unary<T>("sin", "mpfr_sin", &ca::math::impl::sin<T>);
	unary<T>("cos", "mpfr_cos", &ca::math::impl::cos<T>);
	unary<T>("tan", "mpfr_tan", &ca::math::impl::tan<T>);
	unary<T>("sinpi", "mpfr_sinpi", &ca::math::impl::sinpi<T>);
	unary<T>("cospi", "mpfr_cospi", &ca::math::impl::cospi<T>);
	unary<T>("tanpi", "mpfr_tanpi", &ca::math::impl::tanpi<T>);
	unary<T>("asin", "mpfr_asin", &ca::math::impl::asin<T>);
	unary<T>("acos", "mpfr_acos", &ca::math::impl::acos<T>);
	unary<T>("atan", "mpfr_atan", &ca::math::impl::atan<T>);
	unary<T>("asinpi", "mpfr_asinpi", &ca::math::impl::asinpi<T>);
	unary<T>("acospi", "mpfr_acospi", &ca::math::impl::acospi<T>);
	unary<T>("atanpi", "mpfr_atanpi", &ca::math::impl::atanpi<T>);
	unary<T>("sinh", "mpfr_sinh", &ca::math::impl::sinh<T>);
	unary<T>("cosh", "mpfr_cosh", &ca::math::impl::cosh<T>);
	unary<T>("tanh", "mpfr_tanh", &ca::math::impl::tanh<T>);
	unary<T>("asinh", "mpfr_asinh", &ca::math::impl::asinh<T>);
	unary<T>("acosh", "mpfr_acosh", &ca::math::impl::acosh<T>);
	unary<T>("atanh", "mpfr_atanh", &ca::math::impl::atanh<T>);
	unary<T>("cbrt", "mpfr_cbrt", &ca::math::impl::cbrt<T>);
	unary<T>("rsqrt", "mpfr_rec_sqrt", &ca::math::impl::rsqrt<T>);
	binary<T>("atan2", "mpfr_atan2", &ca::math::impl::atan2<T>);
	binary<T>("atan2pi", "mpfr_atan2pi", &ca::math::impl::atan2pi<T>);
	binary<T>("hypot", "mpfr_hypot", &ca::math::impl::hypot<T>);
	binary<T>("pow", "mpfr_pow", &ca::math::impl::pow<T>);
	binary<T>("powr", "mpfr_powr", &ca::math::impl::powr<T>);
	counted<T>("pown", "mpfr_pow_si", &ca::math::impl::pown<T>);
	counted<T>("rootn", "mpfr_rootn_si", &ca::math::impl::rootn<T>);
	counted<T>("compoundn", "mpfr_compound_si", &ca::math::impl::compoundn<T>);
	unary<T>("erf", "mpfr_erf", &ca::math::impl::erf<T>);
	unary<T>("erfc", "mpfr_erfc", &ca::math::impl::erfc<T>);
	unary<T>("tgamma", "mpfr_gamma", &ca::math::impl::tgamma<T>);
	unary<T>("lgamma", "mpfr_lgamma", static_cast<T (*)(T, status&)>(&ca::math::impl::lgamma<T>), &lgamma_unary);
}

auto main(void) -> int {
	library = dlopen("libmpfr.so.6", 2);
	if (library == nullptr) {
		printf("no libmpfr.so.6\n");
		return 1;
	}
	if (const char* text = getenv("CA_MATH_SAMPLES"))
		samples = atoi(text);
	only = getenv("CA_MATH_ONLY");
	if (const char* text = getenv("CA_MATH_SEED"))
		state ^= static_cast<ca::u64>(atoi(text)) * 0xD1B54A32D192ED03ULL;
	init2 = symbol<decltype(init2)>("mpfr_init2");
	clear = symbol<decltype(clear)>("mpfr_clear");
	set_d = symbol<decltype(set_d)>("mpfr_set_d");
	set_ld = symbol<decltype(set_ld)>("mpfr_set_ld");
	set_flt = symbol<decltype(set_flt)>("mpfr_set_flt");
	get_d = symbol<decltype(get_d)>("mpfr_get_d");
	get_ld = symbol<decltype(get_ld)>("mpfr_get_ld");
	get_flt = symbol<decltype(get_flt)>("mpfr_get_flt");
	set_emin = symbol<decltype(set_emin)>("mpfr_set_emin");
	set_emax = symbol<decltype(set_emax)>("mpfr_set_emax");
	get_emin = symbol<decltype(get_emin)>("mpfr_get_emin");
	get_emax = symbol<decltype(get_emax)>("mpfr_get_emax");
	subnormalize = symbol<decltype(subnormalize)>("mpfr_subnormalize");
	check_range = symbol<decltype(check_range)>("mpfr_check_range");
	mpfr_add = symbol<decltype(mpfr_add)>("mpfr_add");
	mpfr_pow = symbol<decltype(mpfr_pow)>("mpfr_pow");
	mpfr_pow_si = symbol<decltype(mpfr_pow_si)>("mpfr_pow_si");
	mpfr_set_si_2exp = symbol<decltype(mpfr_set_si_2exp)>("mpfr_set_si_2exp");
	mpfr_cmp_si_2exp = symbol<decltype(mpfr_cmp_si_2exp)>("mpfr_cmp_si_2exp");
	mpfr_lgamma = symbol<decltype(mpfr_lgamma)>("mpfr_lgamma");
	if (failures != 0)
		return 1;
	all<float>();
	all<double>();
	all<long double>();
	if (failures != 0)
		printf("%d mismatches\n", failures);
	return failures == 0 ? 0 : 1;
}
