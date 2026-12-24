// expect: exit 0
// link: both
// Children's exit descriptors in an io::reactor: a plain watcher learns that each child ended, by
// itself or killed, and wait() then returns at once; an exit descriptor stays readable for poll
// after the child is reaped.
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/io/poll.hpp"
#include "3-system/io/poll_entry.hpp"
#include "3-system/io/poll_events.hpp"
#include "3-system/process/getpid.hpp"
#include "3-system/process/pidfd_open.hpp"
#include "3-system/process/pidfd_send_signal.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/try_waitpid.hpp"
#include "6-resources/io/interest.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/watcher.hpp"
#include "6-resources/process/child.hpp"
#include "6-resources/process/command.hpp"
#include "6-resources/process/stdio.hpp"

using ca::process::command;
using ca::process::stdio;

namespace {

	constexpr int CHILDREN = 8;

	int ended = 0;

	struct exit_watcher final : ca::io::watcher<exit_watcher> {

		ca::process::child child{};
		int code{-1};
		bool failed{false};

		auto on_readable(ca::io::reactor& r) noexcept -> void {

			auto status = child.try_wait();
			failed = !r.unwatch(*this) || !status || !*status;
			if (failed)
				return;
			const auto exit_code = (*status)->exit_code();
			code = exit_code ? *exit_code : 1000 + (*status)->signal().value_or(0);
			++ended;
		}
	};

	exit_watcher watchers[CHILDREN];

	auto is_readable(const int fd) noexcept -> bool {

		ca::sys::poll_entry entry[1]{{fd, ca::sys::poll_events::readable}};
		auto ready = ca::sys::poll(entry, 0);
		return ready && *ready == 1U && entry[0].has(ca::sys::poll_events::readable);
	}

} // namespace

auto main(void) -> int {

	auto reactor = ca::io::reactor::make();
	auto sh = command::make("sh");
	if (!reactor || !sh || !sh->args({"-c", "read code; exit $code"}))
		return 1;
	sh->set_in(stdio::piped());
	for (int i = 0; i < CHILDREN; ++i) {
		auto child = sh->spawn();
		if (!child)
			return 2;
		watchers[i].child = ca::move(*child);
		auto fd = watchers[i].child.exit_descriptor();
		if (!fd || is_readable(*fd) || !reactor->watch(watchers[i], *fd, ca::io::interest::readable))
			return 3;
	}
	auto idle = reactor->run_once(0);
	if (!idle || *idle != 0U || ended != 0)
		return 4;
	for (int i = 0; i < CHILDREN; ++i) {
		const char line[2]{static_cast<char>('0' + i), '\n'};
		if (i == 5 ? !watchers[i].child.kill() : !watchers[i].child.in().write_all(ca::sv::str{line, 2U}))
			return 5;
	}
	if (!reactor->run() || ended != CHILDREN)
		return 6;
	for (int i = 0; i < CHILDREN; ++i) {
		ca::process::child& child = watchers[i].child;
		if (watchers[i].failed || watchers[i].code != (i == 5 ? 1000 + ca::sys::signals::kill : i))
			return 7;
		auto fd = child.exit_descriptor();
		if (!fd || !is_readable(*fd))
			return 8;
		auto gone = ca::sys::pidfd_send_signal(*fd, 0);
		if (gone || gone.error() != ca::errc::no_process || !child.cleanup())
			return 9;
	}
	auto none = ca::sys::try_waitpid(-1);
	if (none || none.error() != ca::errc::no_child)
		return 10;
	auto invalid = ca::sys::pidfd_open(-1);
	if (invalid || invalid.error() != ca::errc::invalid_argument)
		return 11;
	auto own = ca::sys::pidfd_open(ca::sys::getpid());
	if (!own || is_readable(*own) || !ca::sys::pidfd_send_signal(*own, 0) || !ca::sys::close(*own))
		return 12;
	return sh->cleanup() && reactor->cleanup() ? 0 : 13;
}
