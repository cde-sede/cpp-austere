#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/process/signalfd.hpp"
#include "3-system/process/signalfd_read.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/sigprocmask.hpp"
#include "6-resources/io/impl/signal_source.hpp"
#include "6-resources/io/interest.hpp"
#include "6-resources/io/reactor.hpp"


[[nodiscard]] auto ca::io::impl::signal_source::start(ca::io::reactor& r, const ca::sys::signal_set& set) noexcept -> ca::result<void> {

	if (_signals != -1) [[unlikely]]
		return ca::failure{ca::errc::busy};
	if (set.empty() || set.contains(ca::sys::signals::kill) || set.contains(ca::sys::signals::stop) || set.contains(32) || set.contains(33)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	const auto before = ca::sys::sigprocmask(ca::sys::mask_change::block, set);
	if (!before) [[unlikely]]
		return before.propagate();
	for (int signal = 1; signal <= 64; ++signal) {
		if (set.contains(signal) && !before->contains(signal))
			_blocked.add(signal);
	}
	_owner = &r;
	const auto opened = ca::sys::signalfd(set, ca::fs::cloexec_t::OPEN_VALUE | ca::fs::nonblock_t::OPEN_VALUE);
	if (!opened) [[unlikely]] {
		static_cast<void>(this->cleanup());
		return opened.propagate();
	}
	_signals = *opened;
	const auto watched = r.watch(*this, _signals, ca::io::interest::readable);
	if (!watched) [[unlikely]]
		static_cast<void>(this->cleanup());
	return watched;
}

[[nodiscard]] auto ca::io::impl::signal_source::cleanup(void) noexcept -> ca::result<void> {

	ca::result<void> cleaned{};
	if (this->is_watched())
		cleaned = _owner->unwatch(*this);
	if (_signals != -1) {
		const auto closed = ca::sys::close(ca::exchange(_signals, -1));
		if (cleaned && !closed) [[unlikely]]
			cleaned = closed;
	}
	const ca::sys::signal_set blocked = ca::exchange(_blocked, ca::sys::signal_set{});
	_owner = nullptr;
	if (!blocked.empty()) {
		const auto unblocked = ca::sys::sigprocmask(ca::sys::mask_change::unblock, blocked);
		if (cleaned && !unblocked) [[unlikely]]
			cleaned = unblocked.propagate();
	}
	return cleaned;
}

[[nodiscard]] auto ca::io::impl::signal_source::_take(void) const noexcept -> ca::result<ca::sys::signal_info> {
	return ca::sys::signalfd_read(_signals);
}
