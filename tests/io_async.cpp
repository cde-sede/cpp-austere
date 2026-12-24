// expect: exit 0
// link: both
// ca::io::async: results and failures through nested awaits, a pipe echo between two
// coroutines, readiness timeouts and an event against a deadline, sleeping in deadline order,
// frames from a given allocator and failed allocations, a million awaits that never suspend,
// cancellation of a coroutine waiting on a descriptor, on a timer, by another one, by itself,
// before it starts and by reactor::stop, take, cleanup and its refusals.
#include "1-primitives/coroutine/coroutine_handle.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/read.hpp"
#include "3-system/file/write.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/pipe.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/arena.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "6-resources/io/async.hpp"
#include "6-resources/io/interest.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/ready.hpp"
#include "6-resources/io/sleep_for.hpp"
#include "6-resources/io/sleep_until.hpp"
#include "6-resources/io/this_reactor.hpp"

namespace {

	constexpr int NONBLOCKING = ca::fs::cloexec_t::OPEN_VALUE | ca::fs::nonblock_t::OPEN_VALUE;
	constexpr ca::i64 HOUR = ca::i64{3600} * 1000000000;

	// -- an allocator that counts and can refuse -----------------------------

	class counting final {

		ca::usz* _live;
		ca::usz* _allowed;

		public:

			counting(ca::usz& live, ca::usz& allowed) noexcept
			: _live{&live}, _allowed{&allowed} {
			}

			[[nodiscard]] auto allocate(const ca::usz size, const ca::usz alignment) const noexcept -> ca::result<ca::allocation> {
				if (*_allowed == 0U)
					return ca::failure{ca::errc::out_of_memory};
				--*_allowed;
				++*_live;
				return ca::heap{}.allocate(size, alignment);
			}

			auto deallocate(const ca::allocation block, const ca::usz alignment) const noexcept -> void {
				--*_live;
				ca::heap{}.deallocate(block, alignment);
			}

	}; // class counting

	// -- values and failures -------------------------------------------------

	auto half(const int n) noexcept -> ca::io::async<int> {
		if (n % 2 != 0)
			co_return ca::failure{ca::errc::out_of_domain};
		co_return n / 2;
	}

	auto quarter(const int n) noexcept -> ca::io::async<int> {
		auto first = co_await half(n);
		if (!first)
			co_return first.propagate();
		auto second = half(*first);
		co_return co_await ca::move(second);
	}

	auto many(const int count) noexcept -> ca::io::async<int> {
		int total = 0;
		for (int i = 0; i < count; ++i) {
			const auto one = co_await half(2);
			if (!one)
				co_return one.propagate();
			total += *one;
		}
		co_return total;
	}

	auto values(ca::io::reactor& r) noexcept -> int {
		const auto eight = quarter(8).run(r);
		const auto six = quarter(6).run(r);
		if (!eight || *eight != 2 || six || six.error() != ca::errc::out_of_domain)
			return 1;
		const auto loop = many(1000000).run(r);
		return loop && *loop == 1000000 ? 0 : 2;
	}

	// -- descriptors ---------------------------------------------------------

	auto read_some(const int fd, const ca::span<ca::byte> buffer) noexcept -> ca::io::async<ca::usz> {
		for (;;) {
			const auto got = ca::sys::read(fd, buffer);
			if (got || got.error() != ca::errc::try_again)
				co_return got;
			const auto ready = co_await ca::io::ready(fd, ca::io::interest::readable);
			if (!ready)
				co_return ready.propagate();
		}
	}

	auto pinger(const int in, const int out, const int rounds) noexcept -> ca::io::async<int> {
		int done = 0;
		for (; done < rounds; ++done) {
			const ca::byte sent[1] = {static_cast<ca::byte>(done)};
			ca::byte got[8];
			if (!ca::sys::write(out, sent))
				co_return ca::failure{ca::errc::io_error};
			const auto n = co_await read_some(in, got);
			if (!n || *n != 1U || got[0] != static_cast<ca::byte>(done + 1))
				co_return ca::failure{ca::errc::io_error};
		}
		co_return done;
	}

	auto ponger(const int in, const int out) noexcept -> ca::io::async<int> {
		int answered = 0;
		for (;;) {
			ca::byte got[8];
			const auto n = co_await read_some(in, got);
			if (!n)
				co_return n.propagate();
			if (*n == 0U)
				co_return answered;
			const ca::byte back[1] = {static_cast<ca::byte>(got[0] + 1)};
			if (!ca::sys::write(out, back))
				co_return ca::failure{ca::errc::io_error};
			++answered;
		}
	}

	auto descriptors(ca::io::reactor& r) noexcept -> int {
		const auto there = ca::sys::pipe(NONBLOCKING);
		const auto back = ca::sys::pipe(NONBLOCKING);
		if (!there || !back)
			return 11;
		auto server = ponger(there->read_end(), back->write_end());
		if (server.is_started() || !server.start(r) || server.is_done() || !server.is_started())
			return 12;
		const auto again = server.start(r);
		const auto early = server.take();
		if (again || again.error() != ca::errc::busy || early || early.error() != ca::errc::busy)
			return 13;
		const auto pings = pinger(back->read_end(), there->write_end(), 200).run(r);
		if (!pings || *pings != 200 || server.is_done() || r.watched() != 1U)
			return 14;
		if (!ca::sys::close(there->write_end()) || !r.run() || !server.is_done())
			return 15;
		const auto answered = server.take();
		const auto taken = server.take();
		if (!answered || *answered != 200 || taken || taken.error() != ca::errc::invalid_argument)
			return 16;
		if (!server.cleanup() || server.is_live() || !server.cleanup())
			return 17;
		const auto nothing = server.start(r);
		if (nothing || nothing.error() != ca::errc::invalid_argument)
			return 18;
		return ca::sys::close(there->read_end()) && ca::sys::close(back->read_end()) && ca::sys::close(back->write_end()) ? 0 : 19;
	}

	// -- deadlines -----------------------------------------------------------

	auto wait_for(const int fd, const ca::u32 interest, const ca::i64 timeout) noexcept -> ca::io::async<ca::u32> {
		co_return co_await ca::io::ready(fd, interest, timeout);
	}

	int order[4];
	int finished = 0;

	auto sleeper(const int id, const ca::i64 deadline) noexcept -> ca::io::async<void> {
		const auto slept = co_await ca::io::sleep_until(deadline);
		if (!slept || ca::sys::now(ca::sys::clock::monotonic) < deadline)
			co_return ca::failure{ca::errc::io_error};
		order[finished++] = id;
		co_return ca::result<void>{};
	}

	auto deadlines(ca::io::reactor& r) noexcept -> int {
		const auto ends = ca::sys::pipe(NONBLOCKING);
		if (!ends)
			return 21;
		const auto late = wait_for(ends->read_end(), ca::io::interest::readable, 1000000).run(r);
		if (late || late.error() != ca::errc::timed_out || r.watched() != 0U || r.scheduled() != 0U)
			return 22;
		if (!ca::sys::write(ends->write_end(), ca::sv::str{"x"}))
			return 23;
		const auto both = wait_for(ends->read_end(), ca::io::interest::readable, 0).run(r);
		const auto writable = wait_for(ends->write_end(), ca::io::interest::readable | ca::io::interest::writable, HOUR).run(r);
		if (!both || *both != ca::io::interest::readable || !writable || *writable != ca::io::interest::writable || r.scheduled() != 0U)
			return 24;
		if (!ca::sys::close(ends->read_end()))
			return 25;
		const auto broken = wait_for(ends->write_end(), ca::io::interest::none, HOUR).run(r);
		if (!broken || *broken != 0U || !ca::sys::close(ends->write_end()))
			return 26;
		const auto closed = wait_for(-1, ca::io::interest::readable, HOUR).run(r);
		if (closed || closed.error() != ca::errc::bad_descriptor || r.scheduled() != 0U)
			return 27;

		const ca::i64 start = ca::sys::now(ca::sys::clock::monotonic);
		ca::io::async<void> jobs[3] = {sleeper(0, start + 3000000), sleeper(1, start + 1000000), sleeper(2, start + 2000000)};
		for (ca::io::async<void>& job : jobs)
			if (!job.start(r))
				return 28;
		if (r.scheduled() != 3U || !r.run() || finished != 3 || order[0] != 1 || order[1] != 2 || order[2] != 0)
			return 29;
		for (ca::io::async<void>& job : jobs)
			if (!job.take() || !job.cleanup())
				return 30;
		return 0;
	}

	// -- frames --------------------------------------------------------------

	auto from(const counting, const int n) noexcept -> ca::io::async<int> {
		const auto slept = co_await ca::io::sleep_for(0);
		if (!slept)
			co_return slept.propagate();
		co_return n;
	}

	auto two_from(const counting memory) noexcept -> ca::io::async<int> {
		const auto first = co_await from(memory, 1);
		if (!first)
			co_return first.propagate();
		const auto second = co_await from(memory, 2);
		if (!second)
			co_return second.propagate();
		co_return *first + *second;
	}

	auto in_arena(ca::arena&, const int n) noexcept -> ca::io::async<int> {
		const auto slept = co_await ca::io::sleep_for(0);
		co_return slept ? n : 0;
	}

	auto frames(ca::io::reactor& r) noexcept -> int {
		auto arena = ca::arena::make();
		if (!arena)
			return 35;
		const auto six = in_arena(*arena, 6).run(r);
		const auto captured = [&arena](const int n) noexcept -> ca::io::async<int> {
			const auto inside = co_await in_arena(*arena, n);
			co_return inside;
		};
		const auto seven = captured(7).run(r);
		if (!six || *six != 6 || !seven || *seven != 7 || !arena->cleanup())
			return 36;
		ca::usz live = 0U;
		ca::usz allowed = 100U;
		const counting memory{live, allowed};
		auto held = from(memory, 5);
		if (live != 1U || !held.cleanup() || live != 0U)
			return 31;
		const auto three = two_from(memory).run(r);
		if (!three || *three != 3 || live != 0U)
			return 32;

		allowed = 0U;
		auto none = from(memory, 5);
		const auto unstarted = none.start(r);
		const auto untaken = none.take();
		if (none.is_live() || unstarted || unstarted.error() != ca::errc::out_of_memory || untaken || untaken.error() != ca::errc::out_of_memory || !none.cleanup())
			return 33;
		allowed = 2U;
		const auto inner = two_from(memory).run(r);
		if (inner || inner.error() != ca::errc::out_of_memory || live != 0U)
			return 34;
		return 0;
	}

	// -- cancellation --------------------------------------------------------

	struct resource final {
		int held{0};
		int released{0};
		int canceled{0};
	}; // struct resource

	auto holds(resource& it, const int fd, const ca::i64 delay) noexcept -> ca::io::async<int> {
		++it.held;
		if (fd >= 0) {
			const auto ready = co_await ca::io::ready(fd, ca::io::interest::readable, delay);
			it.canceled += !ready && ready.error() == ca::errc::canceled ? 1 : 0;
		} else {
			const auto slept = co_await ca::io::sleep_for(delay);
			it.canceled += !slept && slept.error() == ca::errc::canceled ? 1 : 0;
		}
		const auto after = co_await ca::io::sleep_for(HOUR);
		it.canceled += !after && after.error() == ca::errc::canceled ? 1 : 0;
		++it.released;
		if (!after)
			co_return after.propagate();
		co_return 1;
	}

	auto outer(resource& it, const int fd, const ca::i64 delay) noexcept -> ca::io::async<int> {
		++it.held;
		const auto inside = co_await holds(it, fd, delay);
		++it.released;
		co_return inside;
	}

	auto cancels(ca::io::async<int>& other, const ca::i64 delay) noexcept -> ca::io::async<int> {
		const auto slept = co_await ca::io::sleep_for(delay);
		if (!slept)
			co_return slept.propagate();
		other.cancel();
		co_return other.is_done() ? 1 : 0;
	}

	auto cancels_itself(ca::io::async<int>*& me) noexcept -> ca::io::async<int> {
		const auto refused = me->cleanup();
		if (refused || refused.error() != ca::errc::busy)
			co_return 0;
		me->cancel();
		const auto slept = co_await ca::io::sleep_for(HOUR);
		co_return !slept && slept.error() == ca::errc::canceled ? 1 : 0;
	}

	auto stops(void) noexcept -> ca::io::async<int> {
		ca::io::reactor& r = co_await ca::io::this_reactor();
		r.stop();
		const auto slept = co_await ca::io::sleep_for(HOUR);
		if (!slept)
			co_return slept.propagate();
		co_return 1;
	}

	auto cancellation(ca::io::reactor& r) noexcept -> int {
		const auto ends = ca::sys::pipe(NONBLOCKING);
		if (!ends)
			return 41;

		resource a{};
		auto on_descriptor = outer(a, ends->read_end(), HOUR);
		if (!on_descriptor.start(r) || r.watched() != 1U || r.scheduled() != 1U)
			return 42;
		on_descriptor.cancel();
		if (r.watched() != 0U || r.scheduled() != 0U || a.held != 2 || a.released != 2 || a.canceled != 2 || !on_descriptor.is_done())
			return 43;
		on_descriptor.cancel();
		const auto why = on_descriptor.take();
		if (why || why.error() != ca::errc::canceled || !on_descriptor.cleanup())
			return 44;

		resource b{};
		auto on_timer = outer(b, -1, HOUR);
		if (!on_timer.start(r) || r.scheduled() != 1U || !on_timer.cleanup() || r.scheduled() != 0U || b.released != 2 || on_timer.is_live())
			return 45;

		resource c{};
		auto unstarted = outer(c, -1, HOUR);
		unstarted.cancel();
		if (unstarted.is_started() || !unstarted.cleanup() || c.held != 0)
			return 46;

		resource d{};
		if (!ca::sys::write(ends->write_end(), ca::sv::str{"x"}))
			return 47;
		auto victim = outer(d, ends->read_end(), HOUR);
		if (!victim.start(r))
			return 48;
		victim.cancel();
		const auto quiet = r.run_once(0);
		if (!quiet || *quiet != 0U || d.canceled != 2 || !victim.cleanup())
			return 49;

		resource e{};
		auto same_round = outer(e, -1, 1000000);
		if (!same_round.start(r))
			return 50;
		auto killer = cancels(same_round, 0);
		const auto killed = killer.run(r);
		if (!killed || *killed != 1 || e.canceled != 2 || r.scheduled() != 0U || !same_round.cleanup())
			return 51;

		ca::io::async<int>* me = nullptr;
		auto itself = cancels_itself(me);
		me = &itself;
		if (!itself.start(r) || !itself.is_done())
			return 52;
		const auto self_canceled = itself.take();
		if (!self_canceled || *self_canceled != 1 || !itself.cleanup())
			return 53;

		const auto stopped = stops().run(r);
		if (stopped || stopped.error() != ca::errc::canceled || r.scheduled() != 0U)
			return 54;
		const auto next = quarter(4).run(r);
		if (!next || *next != 1)
			return 55;
		return ca::sys::close(ends->read_end()) && ca::sys::close(ends->write_end()) ? 0 : 56;
	}

	// -- two waiters in one round, awaitables of the program's own -----------

	struct rendezvous final {

		ca::coroutine_handle<> waiting{};

		auto await_ready(void) const noexcept -> bool {
			return false;
		}

		auto await_suspend(const ca::coroutine_handle<> coroutine) noexcept -> void {
			waiting = coroutine;
		}

		auto await_resume(void) const noexcept -> void {
		}

	}; // struct rendezvous

	auto foreign(rendezvous& at) noexcept -> ca::io::async<int> {
		co_await at;
		const auto slept = co_await ca::io::sleep_for(0);
		co_return slept ? 1 : 2;
	}

	auto cancels_peer(const int fd, ca::io::async<int>*& peer, int& wins) noexcept -> ca::io::async<int> {
		const auto ready = co_await ca::io::ready(fd, ca::io::interest::readable);
		if (!ready)
			co_return ready.propagate();
		++wins;
		co_return peer->cleanup() ? 1 : 0;
	}

	auto hazards(ca::io::reactor& r) noexcept -> int {
		const auto one = ca::sys::pipe(NONBLOCKING);
		const auto two = ca::sys::pipe(NONBLOCKING);
		if (!one || !two)
			return 61;
		int wins = 0;
		ca::io::async<int>* first = nullptr;
		ca::io::async<int>* second = nullptr;
		auto a = cancels_peer(one->read_end(), second, wins);
		auto b = cancels_peer(two->read_end(), first, wins);
		 first = &a;
		second = &b;
		if (!a.start(r) || !b.start(r) || !ca::sys::write(one->write_end(), ca::sv::str{"x"}) || !ca::sys::write(two->write_end(), ca::sv::str{"x"}))
			return 62;
		const auto ran = r.run_once(-1);
		if (!ran || *ran != 1U || wins != 1 || a.is_live() == b.is_live() || r.watched() != 0U)
			return 63;
		if (!a.cleanup() || !b.cleanup())
			return 64;

		auto shares = wait_for(one->read_end(), ca::io::interest::readable, HOUR);
		auto again = wait_for(one->read_end(), ca::io::interest::readable, HOUR);
		ca::byte drained[4];
		if (!ca::sys::read(one->read_end(), drained) || !shares.start(r) || !again.start(r) || !again.is_done())
			return 65;
		const auto taken = again.take();
		if (taken || taken.error() != ca::errc::exists || !shares.cleanup() || !again.cleanup())
			return 66;

		rendezvous at{};
		auto job = foreign(at);
		const auto stuck = job.run(r);
		const auto kept = job.cleanup();
		if (stuck || stuck.error() != ca::errc::busy || kept || kept.error() != ca::errc::busy || !job.is_live())
			return 67;
		at.waiting.resume();
		const auto woken = job.take();
		if (!woken || *woken != 2 || !job.cleanup())
			return 68;
		return ca::sys::close(one->read_end()) && ca::sys::close(one->write_end()) && ca::sys::close(two->read_end()) && ca::sys::close(two->write_end()) ? 0 : 69;
	}

} // namespace

auto main(void) -> int {

	auto made = ca::io::reactor::make();
	if (!made)
		return 100;
	ca::io::reactor& r = *made;
	int (*const parts[])(ca::io::reactor&) noexcept = {&values, &descriptors, &deadlines, &frames, &cancellation, &hazards};
	for (const auto part : parts) {
		const int failed = part(r);
		if (failed != 0)
			return failed;
	}
	return r.cleanup() ? 0 : 101;
}
