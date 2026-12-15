// expect: exit 0
// link: freestanding
// Threads reaching a function-local static while another runs its initializer: libca_runtime's
// guard makes them sleep on its futex word until the initializer is done, then all see one value
// and the initializer ran once.
#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/utility/move.hpp"
#include "3-system/thread/thread.hpp"
#include "3-system/thread/yield.hpp"

static constexpr int threads = 6;

static ca::atomic<int> arrived{0};
static ca::atomic<int> made{0};
static ca::atomic<int> agreed{0};

static auto slow(void) noexcept -> int {

	made.fetch_add(1);
	while (arrived.load() < threads)
		ca::sys::yield();
	for (int i = 0; i < 2000; ++i)
		ca::sys::yield();
	return 42;
}

static auto value(void) noexcept -> int {
	static const int computed = slow();
	return computed;
}

static auto reach(void*) noexcept -> void {

	arrived.fetch_add(1);
	if (value() == 42)
		agreed.fetch_add(1);
}

auto main(void) -> int {
	ca::sys::thread started[threads];
	for (ca::sys::thread& t : started) {
		auto made_thread = ca::sys::thread::make(&reach, nullptr);
		if (!made_thread)
			return 1;
		t = ca::move(*made_thread);
	}
	for (ca::sys::thread& t : started)
		if (!t.join())
			return 2;
	if (made.load() != 1)
		return 3;
	return agreed.load() == threads ? 0 : 4;
}
