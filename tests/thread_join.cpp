// expect: exit 0
#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/is_trivially_destructible.hpp"
#include "2-vocabulary/ask.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/trace/context.hpp"
#include "3-system/trace/fail.hpp"
#include "3-system/trace/of.hpp"
#include "4-lifecycle/memory/arena.hpp"
#include "4-lifecycle/unique.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "6-resources/thread/start.hpp"
#include "6-resources/thread/thread.hpp"

static_assert(ca::is_trivially_destructible<ca::thread<int>>);

struct counted final {
	int* _destroyed;
	explicit counted(int* const destroyed) noexcept : _destroyed{destroyed} {}
	counted(counted&& other) noexcept : _destroyed{other._destroyed} { other._destroyed = nullptr; }
	~counted(void) noexcept {
		if (_destroyed != nullptr)
			++*_destroyed;
	}
	auto operator()(void) noexcept -> int { return 5; }
};

struct refuses final {
	[[nodiscard]] auto allocate(ca::usz, ca::usz) const noexcept -> ca::result<ca::allocation> {
		return ca::failure{ca::errc::out_of_memory};
	}
	auto deallocate(ca::allocation, ca::usz) const noexcept -> void {}
};

static auto values(void) noexcept -> int {
	auto nothing = ca::threads::start([](void) noexcept {});
	static_assert(ca::is_same<decltype(nothing), ca::result<ca::thread<void>>>);
	if (!nothing || !nothing->is_live() || !nothing->join() || nothing->is_live() || !nothing->is_finished())
		return 1;
	if (auto again = nothing->join(); again || again.error() != ca::errc::invalid_argument || !nothing->cleanup())
		return 2;

	auto owner = ca::threads::start([](void) noexcept { return ca::unique<int>::make(9); });
	static_assert(ca::is_same<decltype(owner), ca::result<ca::thread<ca::unique<int>>>>);
	if (!owner)
		return 3;
	auto got = owner->join();
	if (!got || **got != 9 || !got->cleanup())
		return 4;
	auto dropped = ca::threads::start([](void) noexcept { return ca::unique<int>::make(9); });
	if (!dropped || !dropped->cleanup() || dropped->is_live())
		return 5;

	int destroyed = 0;
	auto moved = ca::threads::start(counted{&destroyed});
	if (!moved)
		return 6;
	auto five = moved->join();
	if (!five || *five != 5 || destroyed != 1)
		return 7;
	auto small = ca::threads::start(counted{&destroyed}, 1U);
	if (small || small.error() != ca::errc::invalid_argument || destroyed != 2)
		return 8;
	auto starved = ca::threads::start_in(refuses{}, [](void) noexcept {});
	if (starved || starved.error() != ca::errc::out_of_memory)
		return 9;
	return 0;
}

[[nodiscard]] static auto open(void) noexcept -> ca::result<int> {
	return ca::trace::fail(ca::errc::no_entry, "opening");
}

static auto failures(void) noexcept -> int {
	auto failing = ca::threads::start([](void) noexcept -> ca::result<int> {
		auto opened = open();
		if (opened)
			return opened;
		return ca::trace::context(opened.error(), "loading");
	});
	if (!failing)
		return 11;
	const ca::error own = ca::trace::fail(ca::errc::busy, "mine").error();
	auto failed = failing->join();
	if (failed || failed.error() != ca::errc::no_entry || failed.error().trace() == own.trace())
		return 12;
	const ca::error further = ca::trace::context(failed.error(), "joining").error();
	const ca::trace::record trace = ca::trace::of(further);
	if (trace.frames().size() != 3U || trace.frames()[0].message() != ca::sv::str{"opening"} || trace.frames()[2].message() != ca::sv::str{"joining"})
		return 13;
	if (ca::trace::of(own).frames().size() != 0U)
		return 14;

	auto trapping = ca::threads::start([](void) noexcept -> int { ca::trap("half way"); });
	if (!trapping)
		return 15;
	auto trapped = trapping->join();
	if (trapped || trapped.error() != ca::errc::not_recoverable)
		return 16;
	const ca::trace::record trap = ca::trace::of(trapped.error());
	if (trap.frames().size() != 1U || trap.frames()[0].message() != ca::sv::str{"half way"} || (ca_platform(linux) && trap.backtrace().size() == 0U))
		return 17;

	auto raising = ca::threads::start([](void) noexcept { static_cast<void>(open().raise()); });
	if (!raising)
		return 18;
	auto raised = raising->cleanup();
	if (raised || raised.error() != ca::errc::no_entry || ca::trace::of(raised.error()).frames().size() != 2U)
		return 19;

	auto asking = ca::threads::start([](void) noexcept { return ca::ask("anyone", ca::errc::busy); });
	if (!asking)
		return 20;
	auto asked = asking->join();
	return asked && !*asked ? 0 : 21;
}

static auto waiting(void) noexcept -> int {
	ca::latch go{1U};
	auto slow = ca::threads::start([&go](void) noexcept {
		go.wait();
		return 3;
	});
	if (!slow || slow->is_finished() || slow->id() <= 0)
		return 31;
	auto early = slow->join_for(1000000);
	if (early || early.error() != ca::errc::timed_out || !slow->is_live())
		return 32;
	go.count_down();
	auto late = slow->join_for(ca::i64{60} * 1000000000);
	if (!late || *late != 3)
		return 33;
	return 0;
}

static auto many(void) noexcept -> int {
	auto memory = ca::arena::make();
	if (!memory)
		return 41;
	ca::atomic<int> total{0};
	using worker = ca::thread<int, decltype(memory->allocator())>;
	ca::dynamic_array<worker> workers{};
	for (int i = 0; i < 40; ++i) {
		auto started = ca::threads::start_in(*memory, [i, &total](void) noexcept { return total.fetch_add(i), i; }, ca::usz{64U} * 1024U);
		if (!started || !workers.append(ca::move(*started)))
			return 42;
	}
	for (int i = 0; i < 40; ++i) {
		auto joined = workers[static_cast<ca::usz>(i)].join();
		if (!joined || *joined != i)
			return 43;
	}
	return total.load() == 780 && workers.cleanup() && memory->cleanup() ? 0 : 44;
}

auto main(void) -> int {
	if (const int status = values(); status != 0)
		return status;
	if (const int status = failures(); status != 0)
		return status;
	if (const int status = waiting(); status != 0)
		return status;
	return many();
}
