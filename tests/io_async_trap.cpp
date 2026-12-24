// expect: exit 0
// link: both
// Traps in ca::io::async coroutines: one contained by a context in the body, which goes on and
// waits again; one that leaves for a context around run(): the chain is dead (cleanup refuses,
// nothing resumed), the reactor goes on with others.
#include "1-primitives/debug/trap.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/with.hpp"
#include "6-resources/io/async.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/sleep_for.hpp"

namespace {

	auto ignore(const ca::error*) noexcept -> void {
	}

	auto contained(void) noexcept -> ca::io::async<int> {
		const auto first = co_await ca::io::sleep_for(0);
		const auto trapped = ca::with([](void) noexcept { ca::trap("inside"); }, ignore);
		const auto second = co_await ca::io::sleep_for(0);
		co_return first && second && !trapped && trapped.error() == ca::errc::not_recoverable ? 1 : 0;
	}

	auto traps(void) noexcept -> ca::io::async<int> {
		if (!co_await ca::io::sleep_for(0))
			co_return 0;
		ca::trap("outside");
		co_return 1;
	}

	auto calls(int& returned) noexcept -> ca::io::async<int> {
		const auto inner = co_await traps();
		++returned;
		co_return inner;
	}

	auto ticks(int& count) noexcept -> ca::io::async<int> {
		for (int i = 0; i < 5; ++i) {
			const auto slept = co_await ca::io::sleep_for(0);
			if (!slept)
				co_return slept.propagate();
			++count;
		}
		co_return count;
	}

} // namespace

auto main(void) -> int {

	auto made = ca::io::reactor::make();
	if (!made)
		return 1;
	ca::io::reactor& r = *made;
	const auto one = contained().run(r);
	if (!one || *one != 1)
		return 2;

	int count = 0;
	int returned = 0;
	auto other = ticks(count);
	auto dead = calls(returned);
	if (!other.start(r))
		return 3;
	bool finished = false;
	const auto left = ca::with([&](void) noexcept { finished = static_cast<bool>(dead.run(r)); }, ignore);
	if (left || left.error() != ca::errc::not_recoverable || finished || returned != 0)
		return 4;
	const auto refused = dead.cleanup();
	if (refused || refused.error() != ca::errc::busy || dead.is_done())
		return 5;

	if (!r.run() || !other.is_done() || count != 5 || !other.cleanup())
		return 6;
	return r.cleanup() ? 0 : 7;
}
