// expect: exit 0
// link: both
// A process whose own standard streams are closed, in every combination: the pipes, /dev/null and
// descriptors given still reach the right stream of the child, and nothing of ca's lands on 0, 1
// or 2 here. Swapped outputs, each the source of the other.
#include "2-vocabulary/sv/str.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/dup_from.hpp"
#include "3-system/file/fcntl.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/dup2.hpp"
#include "3-system/io/pipe.hpp"
#include "6-resources/process/child.hpp"
#include "6-resources/process/command.hpp"
#include "6-resources/process/stdio.hpp"

using ca::process::command;
using ca::process::stdio;

namespace {

	auto is_open(const int fd) noexcept -> bool {
		return ca::sys::fcntl(fd, ca::fs::descriptor_flags::GET).holds();
	}

	auto reads(ca::fs::descriptor& from, const ca::sv::str expected) noexcept -> bool {

		auto text = from.read_all();
		return text && ca::sv::str{reinterpret_cast<const char*>(text->data()), text->size()} == expected && text->cleanup();
	}

	auto closed(const int mask, const int (&saved)[3]) noexcept -> int {

		auto sh = command::make("sh");
		if (!sh || !sh->args({"-c", "cat; printf err >&2"}))
			return 1;
		for (int fd = 0; fd < 3; ++fd) {
			if ((mask >> fd & 1) != 0 && !ca::sys::close(fd))
				return 2;
		}
		auto got = sh->output(ca::sv::str{"in"});
		sh->set_in(stdio::piped()).set_out(stdio::piped()).set_err(stdio::piped());
		auto child = sh->spawn();
		bool quiet = true;
		for (int fd = 0; fd < 3; ++fd)
			quiet = quiet && is_open(fd) == ((mask >> fd & 1) == 0);
		for (int fd = 0; fd < 3; ++fd) {
			if (!ca::sys::dup2(saved[fd], fd))
				return 3;
		}
		if (!quiet)
			return 4;
		if (!got || !got->succeeded() || got->out() != "in" || got->err() != "err" || !got->cleanup())
			return 5;
		if (!child || !child->in().write_all(ca::sv::str{"more"}) || !child->in().cleanup())
			return 6;
		if (!reads(child->out(), "more") || !reads(child->err(), "err") || !child->wait() || !child->cleanup())
			return 7;
		return sh->cleanup() ? 0 : 8;
	}

	auto swapped(const int (&saved)[3]) noexcept -> int {

		auto one = ca::sys::pipe(ca::fs::cloexec_t::OPEN_VALUE);
		auto two = ca::sys::pipe(ca::fs::cloexec_t::OPEN_VALUE);
		auto sh = command::make("sh");
		if (!one || !two || !sh || !sh->args({"-c", "printf out; printf err >&2"}))
			return 1;
		if (!ca::sys::dup2(one->write_end(), 1) || !ca::sys::dup2(two->write_end(), 2))
			return 2;
		sh->set_out(stdio::from(2)).set_err(stdio::from(1));
		auto child = sh->spawn();
		if (!ca::sys::dup2(saved[1], 1) || !ca::sys::dup2(saved[2], 2))
			return 3;
		if (!ca::sys::close(one->write_end()) || !ca::sys::close(two->write_end()) || !child || !child->wait() || !child->cleanup())
			return 4;
		auto first = ca::fs::descriptor::adopt(one->read_end());
		auto second = ca::fs::descriptor::adopt(two->read_end());
		if (!reads(first, "err") || !reads(second, "out"))
			return 5;
		return first.cleanup() && second.cleanup() && sh->cleanup() ? 0 : 6;
	}

} // namespace

auto main(void) -> int {

	int saved[3]{-1, -1, -1};
	for (int fd = 0; fd < 3; ++fd) {
		auto copy = ca::sys::dup_from(fd, 10, true);
		if (!copy)
			return 1;
		saved[fd] = *copy;
	}
	for (int mask = 0; mask < 8; ++mask) {
		const int code = closed(mask, saved);
		if (code != 0)
			return 10 + mask * 10 + code;
	}
	const int code = swapped(saved);
	return code == 0 ? 0 : 100 + code;
}
