#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/inotify_add.hpp"
#include "3-system/file/inotify_init.hpp"
#include "3-system/file/inotify_read.hpp"
#include "3-system/file/inotify_remove.hpp"
#include "3-system/fs/options.hpp"
#include "6-resources/io/impl/file_source.hpp"
#include "6-resources/io/interest.hpp"
#include "6-resources/io/reactor.hpp"


[[nodiscard]] auto ca::io::impl::file_source::start(ca::io::reactor& r) noexcept -> ca::result<void> {

	if (_files != -1) [[unlikely]]
		return ca::failure{ca::errc::busy};
	const auto opened = ca::sys::inotify_init(ca::fs::cloexec_t::OPEN_VALUE | ca::fs::nonblock_t::OPEN_VALUE);
	if (!opened) [[unlikely]]
		return opened.propagate();
	_owner = &r;
	_files = *opened;
	const auto watched = r.watch(*this, _files, ca::io::interest::readable);
	if (!watched) [[unlikely]]
		static_cast<void>(this->cleanup());
	return watched;
}

[[nodiscard]] auto ca::io::impl::file_source::add(const char* const path, const ca::u32 events) noexcept -> ca::result<int> {
	return ca::sys::inotify_add(_files, path, events);
}

[[nodiscard]] auto ca::io::impl::file_source::remove(const int watch) noexcept -> ca::result<void> {
	return ca::sys::inotify_remove(_files, watch);
}

[[nodiscard]] auto ca::io::impl::file_source::cleanup(void) noexcept -> ca::result<void> {

	if (_ended != nullptr)
		*_ended = true;
	_ended = nullptr;
	ca::result<void> cleaned{};
	if (this->is_watched())
		cleaned = _owner->unwatch(*this);
	_owner = nullptr;
	if (_files != -1) {
		const auto closed = ca::sys::close(ca::exchange(_files, -1));
		if (cleaned && !closed) [[unlikely]]
			cleaned = closed;
	}
	return cleaned;
}

auto ca::io::impl::file_source::_guard(bool* const ended) noexcept -> void {
	_ended = ended;
}

[[nodiscard]] auto ca::io::impl::file_source::_take(const ca::span<ca::byte> buffer) const noexcept -> ca::result<ca::sys::inotify_events> {
	return ca::sys::inotify_read(_files, buffer);
}
