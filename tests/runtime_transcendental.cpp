// expect: exit 0
// link: freestanding
// The transcendental libm functions link against libca_runtime alone and are correctly rounded:
// known results bit for bit, errno set as glibc sets it, and a sin and a cos of the same operand
// (which gcc merges into a sincos call). Operands pass through an asm so nothing is folded.
#include "3-system/error/last_error.hpp"

extern "C" auto exp10(double x) noexcept -> double;
extern "C" auto sinpi(double x) noexcept -> double;
extern "C" auto cospif(float x) noexcept -> float;
extern "C" auto rootn(double x, long long n) noexcept -> double;
extern "C" auto compoundn(double x, long long n) noexcept -> double;
extern "C" int signgam;

template <typename T>
static auto opaque(T value) -> T {
	asm("" : "+m"(value));
	return value;
}

static auto errno_after(const int expected) -> bool {
	const bool same = ca::sys::impl::last_code == expected;
	ca::sys::impl::last_code = 0;
	return same;
}

auto main(void) -> int {
	const double one = opaque(1.0);
	if (__builtin_exp(one) != 0x1.5bf0a8b145769p+1 || __builtin_log(opaque(2.0)) != 0x1.62e42fefa39efp-1)
		return 1;
	if (__builtin_sin(one) != 0x1.aed548f090ceep-1 || __builtin_cos(one) != 0x1.14a280fb5068cp-1)
		return 2;
	if (__builtin_pow(opaque(2.0), opaque(0.5)) != 0x1.6a09e667f3bcdp+0 || __builtin_pow(opaque(3.0), opaque(4.0)) != 81.0)
		return 3;
	if (exp10(opaque(23.0)) != 1e23 || __builtin_cbrt(opaque(27.0)) != 3.0 || __builtin_hypot(opaque(3.0), opaque(4.0)) != 5.0)
		return 4;
	if (sinpi(opaque(0.5)) != 1.0 || cospif(opaque(1.0F)) != -1.0F || rootn(opaque(-8.0), 3) != -2.0 || compoundn(opaque(1.0), 10) != 1024.0)
		return 5;
	if (__builtin_sinf(opaque(1.0F)) != 0x1.aed548p-1F || __builtin_expl(opaque(1.0L)) != 0xa.df85458a2bb4a9bp-2L)
		return 6;
	if (__builtin_log(opaque(-1.0)) == __builtin_log(opaque(-1.0)) || !errno_after(33))
		return 7;
	if (__builtin_log(opaque(0.0)) != -__builtin_inf() || !errno_after(34))
		return 8;
	if (__builtin_exp(opaque(1000.0)) != __builtin_inf() || !errno_after(34))
		return 9;
	if (__builtin_atan2(opaque(1.0), opaque(1.0)) != 0x1.921fb54442d18p-1 || __builtin_tanh(opaque(0.5)) != 0x1.d9353d7568af3p-2)
		return 10;
	if (__builtin_erf(one) != 0x1.af767a741088bp-1 || __builtin_erfc(opaque(2.0)) != 0x1.328f5ec350e67p-8)
		return 11;
	if (__builtin_tgamma(opaque(5.0)) != 24.0 || __builtin_tgamma(opaque(0.5)) != 0x1.c5bf891b4ef6bp+0)
		return 12;
	if (__builtin_lgamma(opaque(10.5)) != 0x1.be199a0f64394p+3 || __builtin_lgamma(opaque(-0.5)) != 0x1.43f89a3f0edd6p+0 || signgam != -1)
		return 13;
	if (__builtin_tgamma(opaque(-1.0)) == __builtin_tgamma(opaque(-1.0)) || !errno_after(33))
		return 14;
	if (__builtin_lgamma(opaque(0.0)) != __builtin_inf() || !errno_after(34))
		return 15;
	return ca::sys::impl::last_code;
}
