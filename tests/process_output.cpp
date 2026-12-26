// expect: exit 0
// link: both
// ca::process::command::output: megabytes both ways and on both outputs at once; a child that
// ignores its input, with SIGPIPE at its default; a child killed by a signal; a failing
// allocator kills and reaps the child; sys::write_no_signal and a SIGPIPE already pending.
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/fcntl.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/pipe.hpp"
#include "3-system/process/mask_change.hpp"
#include "3-system/process/raise.hpp"
#include "3-system/process/signal_set.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/sigprocmask.hpp"
#include "3-system/process/sigtimedwait.hpp"
#include "3-system/process/try_waitpid.hpp"
#include "3-system/process/write_no_signal.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "6-resources/process/basic_command.hpp"
#include "6-resources/process/command.hpp"

using ca::process::command;

namespace {

	constexpr ca::usz BIG = ca::usz{3U} << 20U;

	alignas(16) ca::byte big[BIG];

	/* The heap, for blocks under 1 MiB. */
	class small_heap final {

		public:

			static constexpr bool STATELESS = true;

			[[nodiscard]] auto allocate(const ca::usz size, const ca::usz alignment) const noexcept -> ca::result<ca::allocation> {

				if (size >= ca::usz{1U} << 20U)
					return ca::failure{ca::errc::out_of_memory};
				return ca::heap{}.allocate(size, alignment);
			}

			auto deallocate(const ca::allocation block, const ca::usz alignment) const noexcept -> void {
				ca::heap{}.deallocate(block, alignment);
			}

	}; // class small_heap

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

	auto large(void) noexcept -> int {

		auto tee = command::make("tee");
		if (!tee || !tee->arg("/dev/stderr"))
			return 1;
		auto got = tee->output(big);
		if (!got || !got->succeeded() || !is_big(got->out()) || !is_big(got->err()) || !got->cleanup())
			return 2;
		return tee->cleanup() ? 0 : 3;
	}

	auto deaf(void) noexcept -> int {

		auto sh = command::make("sh");
		if (!sh || !sh->args({"-c", "exec <&-; printf done; exit 4"}))
			return 1;
		for (int i = 0; i < 50; ++i) {
			auto got = sh->output(big);
			if (!got || got->status().exit_code() != 4 || got->out() != "done" || !got->cleanup())
				return 2;
		}
		if (!sh->cleanup())
			return 3;
		auto dying = command::make("sh");
		if (!dying || !dying->args({"-c", "printf last; kill -KILL $$"}))
			return 4;
		auto got = dying->output();
		if (!got || got->succeeded() || got->status().signal() != ca::sys::signals::kill || got->out() != "last" || !got->cleanup())
			return 5;
		return dying->cleanup() ? 0 : 6;
	}

	auto exhausted(void) noexcept -> int {

		auto yes = ca::process::basic_command<small_heap>::make("yes");
		if (!yes)
			return 1;
		auto got = yes->output();
		if (got || got.error() != ca::errc::out_of_memory || !yes->cleanup())
			return 2;
		return childless() ? 0 : 3;
	}

	auto quiet_writes(void) noexcept -> int {

		auto ends = ca::sys::pipe(ca::fs::cloexec_t::OPEN_VALUE);
		if (!ends)
			return 1;
		auto four = ca::sys::write_no_signal(ends->write_end(), ca::sv::str{"four"});
		if (!four || *four != 4U || !ca::sys::close(ends->read_end()))
			return 2;
		auto broken = ca::sys::write_no_signal(ends->write_end(), ca::sv::str{"four"});
		if (broken || broken.error() != ca::errc::broken_pipe)
			return 3;
		if (ca_platform(macos))
			return ca::sys::close(ends->write_end()) ? 0 : 8;

		ca::sys::signal_set set;
		set.add(ca::sys::signals::pipe);
		auto before = ca::sys::sigprocmask(ca::sys::mask_change::block, set);
		if (!before || before->contains(ca::sys::signals::pipe))
			return 4;
		auto blocked = ca::sys::write_no_signal(ends->write_end(), ca::sv::str{"four"});
		auto none = ca::sys::sigtimedwait(set, 0);
		if (blocked || none || none.error() != ca::errc::timed_out)
			return 5;
		if (!ca::sys::raise(ca::sys::signals::pipe))
			return 6;
		auto pending = ca::sys::write_no_signal(ends->write_end(), ca::sv::str{"four"});
		auto kept = ca::sys::sigtimedwait(set, 0);
		if (pending || !kept)
			return 7;
		auto after = ca::sys::sigprocmask(ca::sys::mask_change::replace, *before);
		return after && after->contains(ca::sys::signals::pipe) && ca::sys::close(ends->write_end()) ? 0 : 8;
	}

} // namespace

auto main(void) -> int {

	for (ca::usz i = 0U; i < BIG; ++i)
		big[i] = static_cast<ca::byte>(i * 31U ^ i >> 8U);
	const int before = open_descriptors();
	int code = 0;
	if ((code = quiet_writes()) != 0)
		return code;
	if ((code = large()) != 0)
		return 20 + code;
	if ((code = deaf()) != 0)
		return 40 + code;
	if ((code = exhausted()) != 0)
		return 60 + code;
	return childless() && open_descriptors() == before ? 0 : 80;
}
