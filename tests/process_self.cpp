// expect: exit 0
// link: both
// ca::process with this program as the child, so it needs no other (Windows has no sh): arguments
// and environment arrive as given, large input and outputs, exit codes, a killed child, streams
// given and refused, a child that does not read, one that outlives its handle, and exit
// descriptors in a reactor.
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/environment/getenv.hpp"
#include "3-system/environment/setenv.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/read.hpp"
#include "3-system/file/write_all.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/pipe.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/try_waitpid.hpp"
#include "3-system/process/waitpid.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/watcher.hpp"
#include "6-resources/process/command.hpp"
#include "6-resources/process/stdio.hpp"

using ca::process::command;
using ca::process::stdio;

namespace {

	constexpr ca::usz BIG = ca::usz{3U} << 20U;
	constexpr int CHILDREN = 70;

	ca::byte big[BIG];
	const char* program = nullptr;

	auto say(const int fd, const ca::sv::str text) noexcept -> bool {
		return ca::sys::write_all(fd, ca::span<const ca::byte>{reinterpret_cast<const ca::byte*>(text.data()), text.size()}).ok();
	}

	// -- the child ----------------------------------------------------------

	auto copy_input(const bool twice) noexcept -> int {

		ca::byte chunk[4096];
		for (;;) {
			auto got = ca::sys::read(0, chunk);
			if (!got)
				return 90;
			if (*got == 0U)
				return 0;
			const ca::span<const ca::byte> bytes{chunk, *got};
			if (!ca::sys::write_all(1, bytes) || (twice && !ca::sys::write_all(2, bytes)))
				return 91;
		}
	}

	auto run_child(const int count, char** const arguments) noexcept -> int {

		const ca::sv::str what{arguments[1]};
		if (what == "arguments") {
			for (int i = 2; i < count; ++i) {
				if (!say(1, "[") || !say(1, ca::sv::str{arguments[i]}) || !say(1, "]"))
					return 92;
			}
			return 0;
		}
		if (what == "variables") {
			for (int i = 2; i < count; ++i) {
				if (!say(1, ca::sys::getenv(arguments[i]).value_or("unset")) || !say(1, ";"))
					return 93;
			}
			return 0;
		}
		if (what == "copy")
			return copy_input(false);
		if (what == "copy twice")
			return copy_input(true);
		if (what == "code") {
			ca::byte digit[1]{};
			auto got = ca::sys::read(0, digit);
			return got && *got == 1U ? digit[0] - '0' : 94;
		}
		if (what == "deaf")
			return ca::sys::close(0) && say(1, "done") ? 4 : 95;
		if (what == "flood") {
			while (ca::sys::write_all(1, big))
				;
			return 0;
		}
		return 96;
	}

	// -- the parent ---------------------------------------------------------

	auto childless(void) noexcept -> bool {

		auto any = ca::sys::try_waitpid(-1);
		return !any && any.error() == ca::errc::no_child;
	}

	auto arguments(void) noexcept -> int {

		auto self = command::make(program);
		if (!self || !self->args({"arguments", "a b", "", "$HOME;'\"*", "\\", "a\\\\b", "c d\\", "e\\\"f", "%PATH%", "tab\there", "\"\""}))
			return 1;
		auto got = self->output();
		if (!got || !got->succeeded() || got->out() != "[a b][][$HOME;'\"*][\\][a\\\\b][c d\\][e\\\"f][%PATH%][tab\there][\"\"]" || !got->err().empty() || !got->cleanup())
			return 2;
		return self->cleanup() ? 0 : 3;
	}

	auto environment(void) noexcept -> int {

		if (!ca::sys::setenv("CA_KEPT", "caf\u00e9 \u4e16", true) || !ca::sys::setenv("CA_GONE", "gone", true) || !ca::sys::setenv("CA_OLD", "old", true))
			return 1;
		auto self = command::make(program);
		if (!self || !self->args({"variables", "CA_KEPT", "CA_GONE", "CA_OLD", "CA_NEW"}))
			return 2;
		auto same = self->output();
		if (!same || same->out() != "caf\u00e9 \u4e16;gone;old;unset;" || !same->cleanup())
			return 3;
		if (!self->unset_env("CA_GONE") || !self->set_env("CA_NEW", "x=y") || !self->set_env(ca_platform(windows) ? "ca_old" : "CA_OLD", "new"))
			return 4;
		auto changed = self->output();
		if (!changed || changed->out() != "caf\u00e9 \u4e16;unset;new;x=y;" || !changed->cleanup())
			return 5;
		if (!self->clear_env() || !self->set_env("CA_NEW", "alone"))
			return 6;
		auto cleared = self->output();
		if (!cleared || cleared->out() != "unset;unset;unset;alone;" || !cleared->cleanup())
			return 7;
		return self->cleanup() ? 0 : 8;
	}

	template <typename S>
	auto is_big(const S& text) noexcept -> bool {

		if (text.size() != BIG)
			return false;
		for (ca::usz i = 0U; i < BIG; ++i) {
			if (static_cast<ca::byte>(text.data()[i]) != big[i])
				return false;
		}
		return true;
	}

	auto outputs(void) noexcept -> int {

		auto self = command::make(program);
		if (!self || !self->arg("copy twice"))
			return 1;
		auto got = self->output(big);
		if (!got || !got->succeeded() || !is_big(got->out()) || !is_big(got->err()) || !got->cleanup())
			return 2;
		auto nothing = self->output();
		if (!nothing || !nothing->succeeded() || !nothing->out().empty() || !nothing->cleanup() || !self->cleanup())
			return 3;
		auto deaf = command::make(program);
		if (!deaf || !deaf->arg("deaf"))
			return 4;
		for (int i = 0; i < 5; ++i) {
			auto unread = deaf->output(big);
			if (!unread || unread->status().exit_code() != 4 || unread->out() != "done" || !unread->cleanup())
				return 5;
		}
		return deaf->cleanup() ? 0 : 6;
	}

	auto streams(void) noexcept -> int {

		auto ends = ca::sys::pipe(ca::fs::cloexec_t::OPEN_VALUE);
		auto self = command::make(program);
		if (!ends || !self || !self->arg("copy"))
			return 1;
		self->set_in(stdio::piped()).set_out(stdio::from(ends->write_end())).set_err(stdio::null());
		auto child = self->spawn();
		if (!child || !child->in().is_open() || child->out().is_open() || child->err().is_open())
			return 2;
		if (!child->in().write_all(ca::sv::str{"given"}))
			return 3;
		auto running = child->try_wait();
		auto busy = child->cleanup();
		if (!running || running->holds() || busy || busy.error() != ca::errc::busy)
			return 4;
		auto ended = child->wait();
		if (!ended || !ended->succeeded() || !child->cleanup() || !ca::sys::close(ends->write_end()))
			return 5;
		auto reader = ca::fs::descriptor::adopt(ends->read_end());
		auto text = reader.read_all();
		if (!text || ca::sv::str{reinterpret_cast<const char*>(text->data()), text->size()} != "given" || !text->cleanup() || !reader.cleanup())
			return 6;

		self->set_out(stdio::null());
		auto first = self->spawn();
		auto second = self->spawn();
		if (!first || !second)
			return 7;
		auto one = first->wait();
		auto other = second->try_wait();
		if (!one || !one->succeeded() || !other || other->holds() || !second->wait())
			return 8;
		return first->cleanup() && second->cleanup() && self->cleanup() ? 0 : 9;
	}

	auto endings(void) noexcept -> int {

		auto flood = command::make(program);
		if (!flood || !flood->arg("flood"))
			return 1;
		flood->set_out(stdio::piped());
		auto child = flood->spawn();
		if (!child || !child->kill())
			return 2;
		auto killed = child->wait();
		if (!killed || killed->exited() || killed->signal() != ca::sys::signals::kill || !child->cleanup())
			return 3;
		auto unread = flood->spawn();
		if (!unread || !unread->out().cleanup() || !unread->wait() || !unread->cleanup() || !flood->cleanup())
			return 4;

		auto code = command::make(program);
		if (!code || !code->arg("code"))
			return 5;
		code->set_in(stdio::piped());
		auto left = code->spawn();
		if (!left || !left->in().write_all(ca::sv::str{"7"}))
			return 6;
		auto id = left->detach();
		if (!id || left->is_live())
			return 7;
		auto ended = ca::sys::waitpid(*id);
		if (!ended || ended->exit_code() != 7 || ended->child() != *id)
			return 8;
		auto absent = command::make("ca-no-such-program");
		auto nowhere = command::make(program);
		if (!absent || !nowhere || !nowhere->set_directory("/ca-no-such-directory"))
			return 9;
		auto missing = absent->spawn();
		auto lost = nowhere->spawn();
		if (missing || missing.error() != ca::errc::no_entry || lost || lost.error() != ca::errc::no_entry)
			return 10;
		return absent->cleanup() && nowhere->cleanup() && code->cleanup() ? 0 : 11;
	}

	// -- exit descriptors ---------------------------------------------------

	int ended_count = 0;

	struct exit_watcher final : ca::io::watcher<exit_watcher> {

		ca::process::child child{};
		int code{-1};

		auto on_readable(ca::io::reactor& r) noexcept -> void {

			auto status = child.try_wait();
			if (!r.unwatch(*this) || !status || !*status)
				return;
			const auto exit_code = (*status)->exit_code();
			code = exit_code ? *exit_code : 1000 + (*status)->signal().value_or(0);
			++ended_count;
		}
	};

	exit_watcher watchers[CHILDREN];

	/* More children than one thread of Windows waits for at once. */
	auto watched(void) noexcept -> int {

		auto reactor = ca::io::reactor::make();
		auto code = command::make(program);
		if (!reactor || !code || !code->arg("code"))
			return 1;
		code->set_in(stdio::piped());
		for (exit_watcher& watcher : watchers) {
			auto child = code->spawn();
			if (!child)
				return 2;
			watcher.child = ca::move(*child);
			auto fd = watcher.child.exit_descriptor();
			if (!fd || !reactor->watch(watcher, *fd, ca::io::interest::readable))
				return 3;
		}
		auto idle = reactor->run_once(0);
		if (!idle || *idle != 0U || ended_count != 0)
			return 4;
		for (int i = 0; i < CHILDREN; ++i) {
			const char digit[1]{static_cast<char>('0' + i % 10)};
			if (i == 5 ? !watchers[i].child.kill() : !watchers[i].child.in().write_all(ca::sv::str{digit, 1U}))
				return 5;
		}
		if (!reactor->run() || ended_count != CHILDREN)
			return 6;
		for (int i = 0; i < CHILDREN; ++i) {
			if (watchers[i].code != (i == 5 ? 1000 + ca::sys::signals::kill : i % 10) || !watchers[i].child.cleanup())
				return 7;
		}
		return code->cleanup() && reactor->cleanup() ? 0 : 8;
	}

} // namespace

auto main(const int count, char** const given) -> int {

	for (ca::usz i = 0U; i < BIG; ++i)
		big[i] = static_cast<ca::byte>(i * 31U ^ i >> 8U);
	if (count > 1)
		return run_child(count, given);
	program = given[0];
	int code = 0;
	if ((code = arguments()) != 0)
		return code;
	if ((code = environment()) != 0)
		return 10 + code;
	if ((code = outputs()) != 0)
		return 20 + code;
	if ((code = streams()) != 0)
		return 30 + code;
	if ((code = endings()) != 0)
		return 40 + code;
	if ((code = watched()) != 0)
		return 60 + code;
	return childless() ? 0 : 80;
}
