// expect: exit 0
#include "1-primitives/config/platform.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/trace/attach.hpp"
#include "3-system/trace/context.hpp"
#include "3-system/trace/fail.hpp"
#include "3-system/trace/import.hpp"
#include "3-system/trace/of.hpp"
#include "3-system/trace/snapshot.hpp"

auto main(void) -> int {
	ca::error error = ca::trace::fail(ca::errc::no_entry, "zero").error();
	ca::trace::attach(error, ca::trace::backtrace::capture());
	for (int i = 0; i < 40; ++i)
		error = ca::trace::context(error, "more").error();
	const ca::trace::snapshot kept = ca::trace::snapshot::of(error);
	const ca::usz calls = ca::trace::of(error).backtrace().size();

	const ca::error other = ca::trace::fail(ca::errc::busy, "other").error();
	const ca::error untraced = ca::trace::import(ca::trace::snapshot::of(ca::errc::exists).record());
	if (untraced != ca::errc::exists || untraced.trace() != 0U || ca::trace::of(other).frames().size() != 1U)
		return 1;

	const ca::error back = ca::trace::import(kept.record());
	const ca::trace::record trace = ca::trace::of(back);
	if (back != ca::errc::no_entry || back.trace() == 0U || back.trace() == error.trace())
		return 2;
	if (trace.frames().size() != 32U || trace.dropped() != 9U || trace.frames()[0].message() != ca::sv::str{"zero"})
		return 3;
	if (trace.backtrace().size() != calls || (ca_platform(linux) && calls == 0U) || ca::trace::of(other).frames().size() != 0U)
		return 4;
	const ca::error twice = ca::trace::import(trace);
	const ca::trace::record same = ca::trace::of(twice);
	if (twice.trace() == back.trace() || same.frames().size() != 32U || same.dropped() != 9U || same.backtrace().size() != calls)
		return 5;
	return ca::trace::of(ca::trace::context(twice, "one too many").error()).dropped() == 10U ? 0 : 6;
}
