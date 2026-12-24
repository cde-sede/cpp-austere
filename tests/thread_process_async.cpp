// expect: exit 0
// link: both
// Layer 6 together: with SIGTERM watched by the main reactor, threads each run a reactor whose
// coroutine starts a child, ends it with SIGTERM (the child does not inherit the block) and awaits
// its exit descriptor; the signal comes back through join. A coroutine's failure keeps its code on
// join, and a SIGTERM sent to the process reaches the watcher, not a thread.
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/process/getpid.hpp"
#include "3-system/process/kill.hpp"
#include "3-system/process/signal_info.hpp"
#include "3-system/process/signal_set.hpp"
#include "3-system/process/signals.hpp"
#include "6-resources/io/async.hpp"
#include "6-resources/io/interest.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/ready.hpp"
#include "6-resources/io/signal_watcher.hpp"
#include "6-resources/process/child.hpp"
#include "6-resources/process/command.hpp"
#include "6-resources/thread/start.hpp"
#include "6-resources/thread/thread.hpp"

namespace {

	constexpr int THREADS = 4;

	struct terminations final : ca::io::signal_watcher<terminations> {

		int calls{0};

		auto on_signal(ca::io::reactor& r, const ca::sys::signal_info&) noexcept -> void {
			++calls;
			r.stop();
		}
	};

	auto end_of(ca::process::child& child) noexcept -> ca::io::async<int> {

		const auto fd = child.exit_descriptor();
		if (!fd)
			co_return fd.propagate();
		if (const auto sent = child.kill(ca::sys::signals::terminate); !sent)
			co_return sent.propagate();
		if (const auto ended = co_await ca::io::ready(*fd, ca::io::interest::readable); !ended)
			co_return ended.propagate();
		const auto status = child.wait();
		if (!status)
			co_return status.propagate();
		co_return status->signal().value_or(-1);
	}

	auto refused(void) noexcept -> ca::io::async<int> {
		const auto ready = co_await ca::io::ready(-1, ca::io::interest::readable);
		co_return ready ? ca::result<int>{0} : ca::result<int>{ready.propagate()};
	}

	auto run_child(void) noexcept -> ca::result<int> {

		auto r = ca::io::reactor::make();
		auto sleeper = ca::process::command::make("sleep");
		if (!r || !sleeper || !sleeper->arg("1000"))
			return ca::failure{ca::errc::io_error};
		auto child = sleeper->spawn();
		if (!child)
			return child.propagate();
		auto signal = end_of(*child).run(*r);
		if (!child->cleanup() || !sleeper->cleanup() || !r->cleanup())
			return ca::failure{ca::errc::io_error};
		return signal;
	}

	auto run_refused(void) noexcept -> ca::result<int> {

		auto r = ca::io::reactor::make();
		if (!r)
			return r.propagate();
		auto result = refused().run(*r);
		if (!r->cleanup())
			return ca::failure{ca::errc::io_error};
		return result;
	}

} // namespace

auto main(void) -> int {

	auto r = ca::io::reactor::make();
	if (!r)
		return 1;
	ca::sys::signal_set set;
	set.add(ca::sys::signals::terminate);
	terminations watcher{};
	if (!watcher.start(*r, set))
		return 2;

	ca::thread<int> threads[THREADS];
	for (ca::thread<int>& thread : threads) {
		auto started = ca::threads::start(&run_child);
		if (!started)
			return 3;
		thread = ca::move(*started);
	}
	if (!ca::sys::kill(ca::sys::getpid(), ca::sys::signals::terminate) || !r->run() || watcher.calls != 1)
		return 4;
	for (ca::thread<int>& thread : threads) {
		const auto signal = thread.join();
		if (!signal || *signal != ca::sys::signals::terminate)
			return 5;
	}

	auto failing = ca::threads::start(&run_refused);
	if (!failing)
		return 6;
	const auto failed = failing->join();
	if (failed || failed.error() != ca::errc::bad_descriptor)
		return 7;
	return watcher.cleanup() && r->cleanup() ? 0 : 8;
}
