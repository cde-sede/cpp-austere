// expect: exit 0
// link: both
// A write, pwrite or writev of more than 2 GiB moves a part instead of failing, as Linux does:
// macOS refuses it, so ca bounds it. The pages are never touched: /dev/null reads nothing.
#include "3-system/file/close.hpp"
#include "3-system/file/open.hpp"
#include "3-system/file/pwrite.hpp"
#include "3-system/file/write.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/impl/bounded_buffers.hpp"
#include "3-system/io/writev.hpp"
#include "3-system/memory/mmap_anonymous.hpp"
#include "3-system/memory/munmap.hpp"
#include "3-system/memory/protection.hpp"

static constexpr ca::usz LARGE = ca::usz{3} << 30U;
static constexpr ca::usz LIMIT = ca::sys::impl::transfer_limit;

static auto partial(const ca::result<ca::usz>& moved) noexcept -> bool {
	return moved && *moved != 0U && *moved <= LIMIT;
}

auto main(void) -> int {
	auto block = ca::sys::mmap_anonymous(LARGE, ca::sys::protection::read);
	auto sink = ca::sys::open("/dev/null", ca::fs::access::WRITE_ONLY, 0U);
	if (!block || !sink)
		return 1;
	const ca::span<const ca::byte> bytes{block->data(), LARGE};
	if (!partial(ca::sys::write(*sink, bytes)))
		return 2;
	if (!partial(ca::sys::pwrite(*sink, bytes, 0U)))
		return 3;
	const ca::span<const ca::byte> half{block->data(), LARGE / 2U};
	const ca::sys::io_buffer halves[2]{half, half};
	if (!partial(ca::sys::writev(*sink, halves)))
		return 4;
	const ca::sys::io_buffer whole[2]{ca::span<const ca::byte>{}, bytes};
	if (!partial(ca::sys::writev(*sink, whole)))
		return 5;

	ca::sys::io_buffer cut{half};
	const auto first = ca::sys::impl::bounded_buffers(halves, cut);
	if (first.size() != 1U || first.data() != halves)
		return 6;
	const auto start = ca::sys::impl::bounded_buffers(whole, cut);
	if (start.size() != 1U || start.data() != &cut || cut.size() != LIMIT || cut.data() != block->data())
		return 7;
	return ca::sys::munmap(*block) && ca::sys::close(*sink) ? 0 : 8;
}
