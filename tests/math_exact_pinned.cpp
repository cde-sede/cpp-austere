// expect: exit 0
// link: libc
// The exact functions of ca::math give the same bits on every platform: a hash per type and
// rounding mode over special and pseudo-random operands, pinned from Linux, where
// sys_exact_math_libc holds them to glibc. On Windows again in a thread that Windows started,
// at the 53 bits of x87 precision such threads start with.
#include "1-primitives/bit/bit_cast.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/math/impl/exact.hpp"

extern "C" auto printf(const char* format, ...) noexcept -> int;

#if ca_math_exact_available()

struct extended final {
	ca::u64 _significand;
	ca::u16 _sign_exponent;
	ca::u16 _padding[3];
};

static ca::u64 state;
static ca::u64 hash;

static auto next(void) -> ca::u64 {
	state ^= state << 13U;
	state ^= state >> 7U;
	state ^= state << 17U;
	return state;
}

static auto mix(const ca::u64 word) -> void {
	hash = (hash ^ word) * 0x9E3779B97F4A7C15ULL;
	hash ^= hash >> 29U;
}

static auto add(const float x) -> void {
	mix(ca::bit_cast<ca::u32>(x));
}

static auto add(const double x) -> void {
	mix(ca::bit_cast<ca::u64>(x));
}

static auto add(const long double x) -> void {
	const extended bits = ca::bit_cast<extended>(x);
	mix(bits._significand);
	mix(bits._sign_exponent);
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

template <typename T>
static auto random_value(void) -> T {
	const ca::u64 a = next();
	const ca::u64 b = next();
	if constexpr (sizeof(T) == 4U) {
		const ca::u32 near = 0x3F800000U + static_cast<ca::u32>(b % 0x10000000U);
		return ca::bit_cast<float>((b >> 60U) < 8U ? near : static_cast<ca::u32>(a));
	} else if constexpr (sizeof(T) == 8U) {
		const ca::u64 near = 0x3FF0000000000000ULL + b % 0x0400000000000000ULL;
		return ca::bit_cast<double>((b >> 60U) < 8U ? near : a);
	} else {
		const ca::u64 exponent = (b >> 60U) < 8U ? 0x3FF0U + b % 80U : b & 0x7FFFU;
		const ca::u64 integer = exponent == 0U ? 0U : 1ULL << 63U;
		return ca::bit_cast<long double>(extended{(a >> 1U) | integer, static_cast<ca::u16>(exponent | (b >> 40U & 0x8000U)), {}});
	}
}

template <typename T>
static auto value(const ca::usz i) -> T {
	constexpr T specials[] = {T(0), -T(0), T(0.5), T(-0.5), T(1), T(-1), T(1.5), T(2.5), T(-2.5), T(3), T(8388607.5L),
	                          T(4503599627370495.5L), T(4611686018427387904.0L), T(0x1p-126L), T(0x1p-149L), T(1e30L),
	                          T(__builtin_infl()), -T(__builtin_infl()), T(__builtin_nanl(""))};
	constexpr ca::usz count = sizeof specials / sizeof specials[0];
	return i < count ? specials[i] : random_value<T>();
}

template <typename T>
static auto check_pair(const T x, const T y, const T z) -> void {
	namespace math = ca::math::impl;
	math::status s = math::status::none;
	int part = 0;
	T whole = 0;
	add(math::fmod(x, y, s));
	add(math::remainder(x, y, s));
	add(math::remquo(x, y, &part));
	mix(static_cast<ca::u64>(part));
	add(math::sqrt(x, s));
	add(math::floor(x));
	add(math::ceil(x));
	add(math::trunc(x));
	add(math::round(x));
	add(math::roundeven(x));
	add(math::rint(x));
	add(math::nearbyint(x));
	mix(static_cast<ca::u64>(math::lrint(x)));
	mix(static_cast<ca::u64>(math::lround(x)));
	add(math::fmin(x, y));
	add(math::fmax(x, y));
	add(math::fdim(x, y, s));
	add(math::scalbln(x, static_cast<int>(next() % 4400U) - 2200, s));
	add(math::scalbln(x, 2147483647, s));
	add(math::scalbln(x, -2147483647 - 1, s));
	part = 0;
	add(math::frexp(x, &part));
	mix(static_cast<ca::u64>(part));
	add(math::modf(x, &whole));
	add(whole);
	add(math::logb(x));
	mix(static_cast<ca::u64>(math::ilogb(x, s)));
	add(math::nextafter(x, y, s));
	mix(static_cast<ca::u64>(s));
	if constexpr (sizeof(T) <= 8U) {
		add(math::fma(x, y, z));
		add(math::fma_software(x, y, z));
	}
}

template <typename T>
static auto hash_of(const unsigned mode) -> ca::u64 {
	state = 0x9E3779B97F4A7C15ULL;
	hash = 0U;
	set_rounding(mode);
	for (ca::usz i = 0U; i < 24U; ++i) {
		for (ca::usz k = 0U; k < 24U; ++k) {
			const T x = value<T>(i);
			const T y = value<T>(k);
			check_pair<T>(x, y, value<T>((i + k) % 24U));
		}
	}
	for (ca::usz i = 0U; i < 20000U; ++i) {
		const T x = random_value<T>();
		const T y = random_value<T>();
		check_pair<T>(x, y, random_value<T>());
	}
	set_rounding(0U);
	return hash;
}

static constexpr ca::u64 EXPECTED[3][4] = {
	{0x854EDD8CCE123E89ULL, 0xDF64E98F30255E2CULL, 0x1AA76929F9C15220ULL, 0xD93AA914BAF4B659ULL},
	{0xB849672F7D07ACF3ULL, 0x0AF60680369D2D6FULL, 0x28D4E6CE9ED2819DULL, 0x31216475B80C25AAULL},
	{0x25980A35BB4A4F09ULL, 0x334C2076C1B1944DULL, 0xA065C426B770D018ULL, 0x694C4DE0FBFDAB0AULL},
};

static auto check_all(const char* const where) -> int {
	int failures = 0;
	for (unsigned mode = 0U; mode < 4U; ++mode) {
		const ca::u64 got[3] = {hash_of<float>(mode), hash_of<double>(mode), hash_of<long double>(mode)};
		for (int type = 0; type < 3; ++type) {
			if (got[type] == EXPECTED[type][mode])
				continue;
			printf("%s, type %d mode %u: 0x%016llxULL\n", where, type, mode, static_cast<unsigned long long>(got[type]));
			++failures;
		}
	}
	return failures;
}

#if ca_platform(windows)
extern "C" __declspec(dllimport) auto __stdcall CreateThread(void*, ca::usz, unsigned long (__stdcall*)(void*), void*, unsigned long, unsigned long*) -> void*;
extern "C" __declspec(dllimport) auto __stdcall WaitForSingleObject(void*, unsigned long) -> unsigned long;

static auto __stdcall run_in_thread(void* const failures) -> unsigned long {
	const ca::u16 word = 0x027FU;
	asm volatile("fldcw %0" : : "m"(word));
	*static_cast<int*>(failures) = check_all("thread");
	return 0U;
}
#endif

auto main(void) -> int {
	if (check_all("main") != 0)
		return 1;
#if ca_platform(windows)
	int failures = -1;
	void* const thread = CreateThread(nullptr, 0U, run_in_thread, &failures, 0U, nullptr);
	if (thread == nullptr || WaitForSingleObject(thread, 0xFFFFFFFFU) != 0U)
		return 2;
	if (failures != 0)
		return 3;
#endif
	return 0;
}

#else

auto main(void) -> int {
	return 0;
}

#endif
