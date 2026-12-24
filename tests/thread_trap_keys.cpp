// expect: exit 0
// link: both
#include "1-primitives/debug/trap.hpp"
#include "3-system/thread/thread_key_create.hpp"
#include "3-system/thread/thread_key_set.hpp"
#include "6-resources/thread/start.hpp"

static int order = 0;

static auto last(void* const cell) noexcept -> void {
	*static_cast<int*>(cell) = ++order;
}

auto main(void) -> int {
	auto key = ca::sys::thread_key_create(&last);
	if (!key)
		return 1;
	int cell = 0;
	auto thread = ca::threads::start([&cell, slot = *key](void) noexcept {
		if (!ca::sys::thread_key_set(slot, &cell))
			return;
		ca::trap("after setting the key");
	});
	if (!thread || thread->join())
		return 2;
	return cell == 1 ? 0 : 3;
}
