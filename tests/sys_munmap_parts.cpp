// expect: exit 0
// A mapping unmapped in parts, in any order, keeps the rest; dont_need zeroes, a shrink keeps.
#include "ca/error.hpp"
#include "ca/memory.hpp"

static constexpr int READ_WRITE = ca::sys::protection::read | ca::sys::protection::write;

auto main(void) -> int {

	const ca::usz page = ca::sys::page_size();
	for (int round = 0; round < 2000; ++round) {
		auto mapped = ca::sys::mmap_anonymous(64U * page, READ_WRITE);
		if (!mapped)
			return 1;
		ca::byte* const at = mapped->data();
		for (ca::usz i = 0U; i < 64U; ++i)
			at[i * page] = static_cast<ca::byte>(i + 1U);
		if (!ca::sys::munmap(ca::span<ca::byte>{at, 16U * page}))
			return 2;
		if (!ca::sys::munmap(ca::span<ca::byte>{at + 48U * page, 16U * page}))
			return 3;
		if (at[16U * page] != 17U || at[47U * page] != 48U)
			return 4;
		if (!ca::sys::madvise(ca::span<ca::byte>{at + 16U * page, page}, ca::sys::advice::dont_need))
			return 5;
		if (at[16U * page] != 0U || at[17U * page] != 18U)
			return 6;
		auto shrunk = ca::sys::mremap(ca::span<ca::byte>{at + 16U * page, 32U * page}, 8U * page, ca::sys::remapping::in_place);
		if (!shrunk || shrunk->data() != at + 16U * page || at[23U * page] != 24U)
			return 7;
		if (!ca::sys::mprotect(*shrunk, ca::sys::protection::read) || at[23U * page] != 24U)
			return 8;
		if (!ca::sys::munmap(*shrunk))
			return 9;
	}
	return 0;
}
