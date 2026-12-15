// expect: exit 0
// link: libc
// ca::atomic and ca::atomic_ref past integers: a two-word struct, an enum, floats (compared as
// bits), a type without a default constructor; atomic<bool> as a spin lock between threads;
// the op-then-fetch operations; and a struct updated by compare-exchange under contention.
#include "ca/atomic.hpp"
#include "ca/integers.hpp"

#include <pthread.h>

struct alignas(8) range final {
	ca::u32 _begin;
	ca::u32 _end;
};

enum class state : ca::u8 {
	idle,
	busy,
	done,
};

struct handle final {
	ca::u32 _id;

	constexpr explicit handle(const ca::u32 id) noexcept
	: _id{id} {
	}
};

static ca::atomic<bool> lock{false};
static ca::u64 guarded = 0U;
static ca::atomic<range> span{range{0U, 0U}};
static ca::atomic<ca::u32> added{0U};

static auto work(void*) -> void* {

	for (int i = 0; i < 100000; ++i) {
		while (lock.exchange<ca::memory_order::acquire>(true)) {
		}
		++guarded;
		lock.store<ca::memory_order::release>(false);
		added.add_fetch<ca::memory_order::relaxed>(1U);
		range seen = span.load<ca::memory_order::relaxed>();
		while (!span.compare_exchange_weak(seen, range{seen._begin + 1U, seen._end + 2U})) {
		}
	}
	return nullptr;
}

auto main(void) -> int {

	ca::atomic<range> r{range{1U, 2U}};
	range old = r.exchange(range{3U, 4U});
	if (old._begin != 1U || old._end != 2U || r.load()._end != 4U)
		return 1;
	range expected{9U, 9U};
	if (r.compare_exchange_strong(expected, range{5U, 6U}) || expected._begin != 3U)
		return 2;
	if (!r.compare_exchange_strong(expected, range{5U, 6U}) || r.load()._begin != 5U)
		return 3;

	ca::atomic<state> s{state::idle};
	state was = state::idle;
	if (!s.compare_exchange_strong(was, state::busy) || s.exchange(state::done) != state::busy || s.load() != state::done)
		return 4;

	ca::atomic<double> d{-0.0};
	double zero = 0.0;
	if (d.compare_exchange_strong(zero, 1.0) || zero != 0.0)
		return 5;
	d.store(2.5);
	if (d.exchange(0.5) != 2.5 || d.load<ca::memory_order::acquire>() != 0.5)
		return 6;

	ca::atomic<handle> h{handle{7U}};
	if (h.exchange(handle{8U})._id != 7U || h.load()._id != 8U)
		return 7;

	range shared{10U, 20U};
	const ca::atomic_ref<range> ref{shared};
	ref.store(range{11U, 21U});
	if (shared._begin != 11U || ref.load()._end != 21U)
		return 8;
	float level = 1.0F;
	if (ca::atomic_ref<float>{level}.exchange(2.0F) != 1.0F || level != 2.0F)
		return 9;

	ca::atomic<ca::u8> bits{0xF0U};
	if (bits.add_fetch(0x10U) != 0x00U || bits.sub_fetch<ca::memory_order::acq_rel>(1U) != 0xFFU)
		return 10;
	if (bits.and_fetch(0x3CU) != 0x3CU || bits.or_fetch(0x03U) != 0x3FU || bits.xor_fetch(0x0FU) != 0x30U)
		return 11;
	if (bits.nand_fetch(0x10U) != 0xEFU || bits.fetch_nand<ca::memory_order::relaxed>(0x0FU) != 0xEFU || bits.load() != 0xF0U)
		return 12;
	ca::i64 word = -1;
	const ca::atomic_ref<ca::i64> wref{word};
	if (wref.add_fetch(2) != 1 || wref.fetch_nand(1) != 1 || word != -2 || wref.nand_fetch(-1) != 1 || wref.xor_fetch(3) != 2)
		return 13;

	pthread_t threads[4];
	for (pthread_t& thread : threads)
		if (pthread_create(&thread, nullptr, work, nullptr) != 0)
			return 14;
	for (const pthread_t thread : threads)
		pthread_join(thread, nullptr);
	const range final_span = span.load();
	if (guarded != 400000U || added.load() != 400000U || final_span._begin != 400000U || final_span._end != 800000U)
		return 15;
	return 0;
}
