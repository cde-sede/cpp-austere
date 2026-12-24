#include "3-system/trace/impl/trace_state.hpp"
#include "3-system/trace/of.hpp"
#include "3-system/trace/snapshot.hpp"


static_assert(sizeof(ca::trace::impl::trace_state::_frames) == ca::usz{32U} * sizeof(ca::trace::frame));

[[nodiscard]] auto ca::trace::snapshot::of(const ca::error error) noexcept -> self {
	return self{ca::trace::of(error)};
}
