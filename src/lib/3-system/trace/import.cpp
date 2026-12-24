#include "1-primitives/integers/usz.hpp"
#include "3-system/trace/impl/trace_state.hpp"
#include "3-system/trace/import.hpp"


[[nodiscard, gnu::cold]] auto ca::trace::import(const ca::trace::record& record) noexcept -> ca::error {

	const ca::borrowed_slice<const ca::trace::frame> frames = record.frames();
	if (frames.size() == 0U)
		return ca::error{record.error().code()};
	ca::trace::impl::trace_state& state = ca::trace::impl::current;
	const ca::usz kept = ca::min(frames.size(), ca::trace::impl::CAPACITY);
	const ca::trace::backtrace backtrace{record.backtrace()};
	for (ca::usz i = 0U; i < kept; ++i)
		state._frames[i] = frames[i];
	       state._id = ca::trace::impl::next_id();
	     state._code = record.error().code();
	     state._size = kept;
	  state._dropped = record.dropped() + (frames.size() - kept);
	state._backtrace = backtrace;
	return ca::error{state._code, state._id};
}
