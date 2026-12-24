// expect: exit 0
// link: both
// ca::process::command and child: arguments, environment, directory, group and signal mask reach
// the program; each kind of stream; exec and chdir failures reported by spawn, without a child
// left; statuses; cleanup of a running child; detach; no descriptor or zombie left behind.
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/environment/setenv.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/fcntl.hpp"
#include "3-system/file/write_all.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/pipe.hpp"
#include "3-system/process/getpgid.hpp"
#include "3-system/process/mask_change.hpp"
#include "3-system/process/signal_set.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/sigprocmask.hpp"
#include "3-system/process/try_waitpid.hpp"
#include "3-system/process/waitpid.hpp"
#include "4-lifecycle/memory/arena.hpp"
#include "4-lifecycle/memory/arena_allocator.hpp"
#include "6-resources/process/basic_command.hpp"
#include "6-resources/process/child.hpp"
#include "6-resources/process/command.hpp"
#include "6-resources/process/output.hpp"
#include "6-resources/process/stdio.hpp"

using ca::process::command;
using ca::process::stdio;

namespace {

	auto open_descriptors(void) noexcept -> int {

		int count = 0;
		for (int fd = 0; fd < 256; ++fd) {
			if (ca::sys::fcntl(fd, ca::fs::descriptor_flags::GET))
				++count;
		}
		return count;
	}

	auto childless(void) noexcept -> bool {

		auto any = ca::sys::try_waitpid(-1);
		return !any && any.error() == ca::errc::no_child;
	}

	/* The output of `sh -c script`, compared, with what prepare does to the command. */
	template <typename F>
	auto prints(const ca::sv::str script, const ca::sv::str expected, F&& prepare) noexcept -> bool {

		auto sh = command::make("sh");
		if (!sh || !sh->args({"-c", script}) || !prepare(*sh))
			return false;
		auto got = sh->output();
		if (!got)
			return false;
		const bool same = got->succeeded() && got->out() == expected && got->err().empty();
		return got->cleanup() && sh->cleanup() && same;
	}

	auto arguments(void) noexcept -> int {

		auto printf = command::make("printf");
		if (!printf || !printf->arg("[%s]") || !printf->args({"a b", "", "$HOME;'\"*", "caf\u00e9"}))
			return 1;
		for (int twice = 0; twice < 2; ++twice) {
			auto got = printf->output();
			if (!got || !got->succeeded() || got->out() != "[a b][][$HOME;'\"*][caf\u00e9]" || !got->cleanup())
				return 2;
		}
		auto nul = printf->args({"fine", ca::sv::str{"a\0b", 3U}});
		if (nul || nul.error() != ca::errc::invalid_argument)
			return 3;
		auto same = printf->output();
		if (!same || same->out() != "[a b][][$HOME;'\"*][caf\u00e9]" || !same->cleanup())
			return 4;
		auto empty = command::make(ca::sv::str{"\0", 1U});
		if (empty || empty.error() != ca::errc::invalid_argument)
			return 5;
		return printf->cleanup() ? 0 : 6;
	}

	auto environment(void) noexcept -> int {

		if (!ca::sys::setenv("CA_KEPT", "kept", true) || !ca::sys::setenv("CA_GONE", "gone", true) || !ca::sys::setenv("CA_GONER", "goner", true))
			return 1;
		const ca::sv::str show = "printf '%s,%s,%s,%s' \"$CA_KEPT\" \"${CA_GONE-unset}\" \"$CA_GONER\" \"$CA_NEW\"";
		if (!prints(show, "kept,gone,goner,", [](command&) { return true; }))
			return 2;
		const auto changed = [](command& c) {
			return c.set_env("CA_NEW", "first") && c.set_env("CA_NEW", "x=y") && c.unset_env("CA_GONE").holds();
		};
		if (!prints(show, "kept,unset,goner,x=y", changed))
			return 3;
		const auto cleared = [](command& c) {
			return c.set_env("CA_KEPT", "lost") && c.clear_env() && c.set_env("CA_NEW", "").holds();
		};
		if (!prints(show, ",unset,,", cleared))
			return 4;
		auto env = command::make("env");
		if (!env || !env->clear_env())
			return 5;
		auto none = env->output();
		if (!none || !none->succeeded() || !none->out().empty() || !none->cleanup())
			return 6;
		for (const ca::sv::str name : {ca::sv::str{""}, ca::sv::str{"A=B"}, ca::sv::str{"A\0", 2U}}) {
			auto refused = env->set_env(name, "v");
			auto unset = env->unset_env(name);
			if (refused || refused.error() != ca::errc::invalid_argument || unset || unset.error() != ca::errc::invalid_argument)
				return 7;
		}
		return env->cleanup() ? 0 : 8;
	}

	auto settings(void) noexcept -> int {

		if (!prints("pwd -P", "/\n", [](command& c) { return c.set_directory("/").holds(); }))
			return 1;
		auto shell = command::make("./sh");
		if (!shell || !shell->args({"-c", "exit 9"}) || !shell->set_directory("/bin"))
			return 2;
		auto relative = shell->output();
		if (!relative || relative->status().exit_code() != 9 || !relative->cleanup() || !shell->cleanup())
			return 3;

		ca::sys::signal_set term;
		term.add(ca::sys::signals::terminate);
		auto cat = command::make("cat");
		auto before = ca::sys::sigprocmask(ca::sys::mask_change::block, term);
		if (!cat || !before)
			return 4;
		cat->set_in(stdio::piped()).set_out(stdio::null()).set_process_group(0);
		auto child = cat->spawn();
		if (!child)
			return 5;
		auto group = ca::sys::getpgid(child->id());
		if (!group || *group != child->id() || !child->kill(ca::sys::signals::terminate))
			return 6;
		auto ended = child->wait();
		if (!ended || ended->signal() != ca::sys::signals::terminate || !child->cleanup())
			return 7;
		return ca::sys::sigprocmask(ca::sys::mask_change::replace, *before) && cat->cleanup() ? 0 : 8;
	}

	auto streams(void) noexcept -> int {

		auto ends = ca::sys::pipe(ca::fs::cloexec_t::OPEN_VALUE);
		auto sh = command::make("sh");
		if (!ends || !sh || !sh->args({"-c", "cat; printf err >&2"}))
			return 1;
		sh->set_in(stdio::piped()).set_out(stdio::from(ends->write_end())).set_err(stdio::from(ends->write_end()));
		auto child = sh->spawn();
		if (!child || !child->in().is_open() || child->out().is_open() || child->err().is_open())
			return 2;
		if (!child->in().write_all(ca::sv::str{"out "}))
			return 3;
		auto running = child->try_wait();
		if (!running || running->holds())
			return 4;
		auto busy = child->cleanup();
		if (busy || busy.error() != ca::errc::busy || !child->is_live() || !child->in().is_open())
			return 5;
		auto ended = child->wait();
		if (!ended || !ended->succeeded() || child->in().is_open())
			return 6;
		auto again = child->wait();
		auto tried = child->try_wait();
		if (!again || !again->succeeded() || !tried || !*tried || !(*tried)->succeeded())
			return 7;
		auto dead = child->kill();
		if (dead || dead.error() != ca::errc::no_process)
			return 8;
		auto gone = child->detach();
		if (gone || gone.error() != ca::errc::no_child || !child->cleanup() || child->is_live() || !child->cleanup())
			return 9;
		if (!ca::sys::close(ends->write_end()))
			return 10;
		auto reader = ca::fs::descriptor::adopt(ends->read_end());
		auto text = reader.read_all();
		if (!text || ca::sv::str{reinterpret_cast<const char*>(text->data()), text->size()} != "out err" || !text->cleanup() || !reader.cleanup())
			return 11;

		sh->set_in(stdio::null()).set_out(stdio::piped()).set_err(stdio::null());
		auto partial = sh->output();
		if (!partial || !partial->succeeded() || !partial->out().empty() || !partial->err().empty() || !partial->cleanup())
			return 12;
		return sh->cleanup() ? 0 : 13;
	}

	auto failures(void) noexcept -> int {

		const int before = open_descriptors();
		auto absent = command::make("ca-no-such-program");
		if (!absent)
			return 1;
		absent->set_in(stdio::piped()).set_out(stdio::piped()).set_err(stdio::piped());
		auto child = absent->spawn();
		if (child || child.error() != ca::errc::no_entry)
			return 2;
		auto output = absent->output();
		if (output || output.error() != ca::errc::no_entry || !absent->cleanup())
			return 3;
		auto denied = command::make("/etc/passwd");
		if (!denied)
			return 4;
		auto refused = denied->spawn();
		if (refused || refused.error() != ca::errc::access_denied || !denied->cleanup())
			return 5;
		auto nowhere = command::make("sh");
		if (!nowhere || !nowhere->set_directory("/ca-no-such-directory"))
			return 6;
		auto lost = nowhere->spawn();
		if (lost || lost.error() != ca::errc::no_entry)
			return 7;
		if (!nowhere->set_directory(""))
			return 8;
		for (const int bad : {-1, 250}) {
			nowhere->set_out(stdio::from(bad));
			auto closed = nowhere->spawn();
			if (closed || closed.error() != ca::errc::bad_descriptor)
				return 9;
		}
		return nowhere->cleanup() && childless() && open_descriptors() == before ? 0 : 10;
	}

	auto in_arena(void) noexcept -> int {

		auto arena = ca::arena::make();
		if (!arena)
			return 1;
		auto sh = ca::process::basic_command<ca::arena_allocator>::make_in(arena->allocator(), "sh");
		if (!sh || !sh->args({"-c", "printf %s \"$CA_ARENA\"; printf %100000s >&2"}) || !sh->set_env("CA_ARENA", "a value longer than what fits inline"))
			return 2;
		auto got = sh->output();
		if (!got || got->out() != "a value longer than what fits inline" || got->err().size() != 100000U)
			return 3;
		return got->cleanup() && sh->cleanup() && arena->cleanup() ? 0 : 4;
	}

	/* The first ends at the end of its input although the second, started later, still runs: it
	   did not get the first one's pipe. */
	auto siblings(void) noexcept -> int {

		auto cat = command::make("cat");
		if (!cat)
			return 1;
		cat->set_in(stdio::piped()).set_out(stdio::null());
		auto first = cat->spawn();
		auto second = cat->spawn();
		if (!first || !second)
			return 2;
		auto ended = first->wait();
		auto running = second->try_wait();
		if (!ended || !ended->succeeded() || !running || running->holds() || !second->wait())
			return 3;
		return first->cleanup() && second->cleanup() && cat->cleanup() ? 0 : 4;
	}

	auto owners(void) noexcept -> int {

		auto sh = command::make("sh");
		if (!sh || !sh->args({"-c", "read x; exit 5"}))
			return 1;
		sh->set_in(stdio::piped());
		auto child = sh->spawn();
		if (!child)
			return 2;
		ca::process::child moved;
		if (moved.is_live() || !moved.cleanup())
			return 3;
		auto never = moved.wait();
		if (never || never.error() != ca::errc::no_child)
			return 4;
		moved = ca::move(*child);
		if (child->is_live() || !moved.is_live())
			return 5;
		auto id = moved.detach();
		if (!id || moved.is_live())
			return 6;
		auto ended = ca::sys::waitpid(*id);
		if (!ended || ended->exit_code() != 5)
			return 7;

		auto stolen = sh->spawn();
		if (!stolen || !stolen->in().cleanup() || !ca::sys::waitpid(stolen->id()))
			return 8;
		auto lost = stolen->wait();
		if (lost || lost.error() != ca::errc::no_child)
			return 9;
		auto unkilled = stolen->kill();
		if (unkilled || unkilled.error() != ca::errc::no_process || !stolen->cleanup() || stolen->is_live())
			return 10;
		return sh->cleanup() ? 0 : 11;
	}

} // namespace

auto main(void) -> int {

	const int before = open_descriptors();
	int code = 0;
	if ((code = arguments()) != 0)
		return code;
	if ((code = environment()) != 0)
		return 20 + code;
	if ((code = settings()) != 0)
		return 40 + code;
	if ((code = streams()) != 0)
		return 60 + code;
	if ((code = failures()) != 0)
		return 80 + code;
	if ((code = owners()) != 0)
		return 100 + code;
	if ((code = in_arena()) != 0)
		return 120 + code;
	if ((code = siblings()) != 0)
		return 130 + code;
	return childless() && open_descriptors() == before ? 0 : 140;
}
