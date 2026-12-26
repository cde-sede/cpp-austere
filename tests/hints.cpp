// expect: exit 0
// link: both
// The layer-1 hints and machine reads: assume_aligned (compile time too), ca_expect and
// ca_expect_with_probability keep their value, return_address lands just after the call in
// its caller, the thread pointer is the control block's self pointer above the static
// thread-local block (on Windows the thread environment block, self pointer at 0x30; on macOS the thread's pthread_t), clear_instruction_cache accepts a range.
#include "ca/config.hpp"
#include "ca/debug.hpp"
#include "ca/integers.hpp"
#include "ca/memory.hpp"

#if ca_platform(macos)
#include <pthread.h>
#endif

alignas(64) static constinit int table[16] = {};
static thread_local int local = 7;
static volatile long seen = 3;

static_assert(ca::assume_aligned<64U>(&table[0]) == &table[0]);

[[gnu::noinline]] static auto where(void) noexcept -> const void* {
	return ca::impl::return_address();
}

[[gnu::noinline]] static auto caller(void) noexcept -> const void* {

	const void* const back = where();
	asm volatile("" ::: "memory");
	return back;
}

auto main(void) -> int {

	int* const aligned = ca::assume_aligned<64U>(&table[0]);
	aligned[3] = 5;
	if (table[3] != 5)
		return 1;
	const long value = seen;
	if (ca_expect(value, 0L) != 3L || ca_expect_with_probability(value == 3L, 1L, 0.9) != 1L)
		return 2;
	if (ca_expect(value > 2L, 1L)) [[likely]]
		seen = 4;
	if (seen != 4L)
		return 3;
	const char* const back = static_cast<const char*>(caller());
	const char* const start = reinterpret_cast<const char*>(&caller);
	if (back <= start || back > start + 256)
		return 4;
#if ca_platform(windows)
	char* const block = static_cast<char*>(ca::impl::thread_pointer());
	if (*reinterpret_cast<char**>(block + 0x30) != block || local != 7)
		return 5;
#elif ca_platform(macos)
	if (ca::impl::thread_pointer() != pthread_self() || local != 7)
		return 5;
#elif ca_architecture(x86_64)
	char* const pointer = static_cast<char*>(ca::impl::thread_pointer());
	if (*reinterpret_cast<char**>(pointer) != pointer)
		return 5;
	const char* const variable = reinterpret_cast<const char*>(&local);
	if (variable >= pointer || pointer - variable > 65536 || local != 7)
		return 6;
#endif
	ca::clear_instruction_cache(&table[0], &table[16]);
	return 0;
}
