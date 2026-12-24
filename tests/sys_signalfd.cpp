// expect: exit 0
// link: both
// ca::sys::signalfd: nothing pending, number, sender, code and value of what sigqueue and kill
// sent, lowest number first; signalfd_change; bad flags and descriptors.
#include "1-primitives/integers/i64.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/process/getpid.hpp"
#include "3-system/process/getuid.hpp"
#include "3-system/process/kill.hpp"
#include "3-system/process/signalfd.hpp"
#include "3-system/process/signalfd_change.hpp"
#include "3-system/process/signalfd_read.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/sigprocmask.hpp"
#include "3-system/process/sigqueue.hpp"

auto main(void) -> int {

	ca::sys::signal_set set{};
	set.add(ca::sys::signals::user1).add(ca::sys::signals::user2);
	if (!ca::sys::sigprocmask(ca::sys::mask_change::block, set))
		return 1;
	const int flags = ca::fs::cloexec_t::OPEN_VALUE | ca::fs::nonblock_t::OPEN_VALUE;
	const auto fd = ca::sys::signalfd(set, flags);
	if (!fd)
		return 2;
	const auto none = ca::sys::signalfd_read(*fd);
	if (none || none.error() != ca::errc::try_again)
		return 3;

	const ca::i32 me = ca::sys::getpid();
	constexpr ca::i64 value = -0x1234'5678'9ABC;
	if (!ca::sys::sigqueue(me, ca::sys::signals::user2, value) || !ca::sys::kill(me, ca::sys::signals::user1))
		return 4;
	const auto first = ca::sys::signalfd_read(*fd);
	if (!first || first->signal() != ca::sys::signals::user1 || first->code() != ca::sys::signal_codes::user || first->sender() != me || first->queued())
		return 5;
	const auto second = ca::sys::signalfd_read(*fd);
	if (!second || second->signal() != ca::sys::signals::user2 || !second->queued() || second->value() != value || second->user() != ca::sys::getuid())
		return 6;

	ca::sys::signal_set only{};
	only.add(ca::sys::signals::user2);
	if (!ca::sys::signalfd_change(*fd, only) || !ca::sys::kill(me, ca::sys::signals::user1))
		return 7;
	const auto kept = ca::sys::signalfd_read(*fd);
	if (kept || kept.error() != ca::errc::try_again)
		return 8;
	if (!ca::sys::signalfd_change(*fd, set))
		return 9;
	const auto back = ca::sys::signalfd_read(*fd);
	if (!back || back->signal() != ca::sys::signals::user1)
		return 10;

	const auto bad_flags = ca::sys::signalfd(set, 1);
	const auto bad_change = ca::sys::signalfd_change(-1, set);
	if (bad_flags || bad_flags.error() != ca::errc::invalid_argument || bad_change || bad_change.error() != ca::errc::bad_descriptor)
		return 11;
	const auto not_one = ca::sys::signalfd_change(0, set);
	if (not_one)
		return 12;
	return ca::sys::close(*fd) ? 0 : 13;
}
