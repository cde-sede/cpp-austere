// expect: exit 0
// link: libc
// ca::atomic_ref: every operation on objects it does not hold, copies sharing the object,
// pointers, and the counts of threads incrementing one field through their own refs.
#include "1-primitives/atomic/atomic_ref.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"

#include <pthread.h>

struct pair final {
	ca::u32 _low;
	ca::u32 _high;
};

static constexpr int threads = 4;
static constexpr int rounds = 100000;

static ca::u64 shared = 0U;

static auto count(void*) -> void* {

	const ca::atomic_ref<ca::u64> word{shared};
	for (int i = 0; i < rounds; ++i)
		word.fetch_add<ca::memory_order::relaxed>(1U);
	return nullptr;
}

auto main(void) -> int {
	pair p{0U, 0U};
	const ca::atomic_ref<ca::u32> high{p._high};
	if (high.address() != &p._high || high.load() != 0U)
		return 1;
	high.store<ca::memory_order::release>(5U);
	if (p._high != 5U || p._low != 0U)
		return 2;
	if (high.exchange(7U) != 5U || high.fetch_add(3U) != 7U || high.fetch_sub<ca::memory_order::acq_rel>(2U) != 10U)
		return 3;
	if (high.fetch_or(0xf0U) != 8U || high.fetch_and(0x0fU) != 0xf8U || high.fetch_xor(0x0cU) != 8U || p._high != 4U)
		return 4;

	const ca::atomic_ref<ca::u32> copy = high;
	ca::u32 expected = 3U;
	if (copy.compare_exchange_strong(expected, 9U) || expected != 4U)
		return 5;
	if (!copy.compare_exchange_strong<ca::memory_order::acquire>(expected, 9U) || high.load<ca::memory_order::relaxed>() != 9U)
		return 6;
	expected = 9U;
	while (!high.compare_exchange_weak<ca::memory_order::release>(expected, 11U)) {
	}
	if (p._high != 11U)
		return 7;

	int a = 1;
	int b = 2;
	int* slot = &a;
	const ca::atomic_ref<int*> pointer{slot};
	int* seen = &a;
	if (!pointer.compare_exchange_strong(seen, &b) || slot != &b || pointer.exchange(&a) != &b || *pointer.load() != 1)
		return 8;

	bool flag = false;
	if (ca::atomic_ref<bool>{flag}.exchange(true) || !flag)
		return 9;

	pthread_t ids[threads];
	for (pthread_t& id : ids)
		if (pthread_create(&id, nullptr, &count, nullptr) != 0)
			return 10;
	for (const pthread_t id : ids)
		pthread_join(id, nullptr);
	if (shared != static_cast<ca::u64>(threads) * rounds)
		return 11;
	return 0;
}
