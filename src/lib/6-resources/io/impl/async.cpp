#include "1-primitives/coroutine/noop_coroutine.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/io/epoll_events.hpp"
#include "6-resources/io/impl/async_state.hpp"
#include "6-resources/io/impl/async_wait.hpp"
#include "6-resources/io/interest.hpp"
#include "6-resources/io/reactor.hpp"


// -- STATE ------------------------------------------------------------------

auto ca::io::impl::async_state::start(const ca::coroutine_handle<> coroutine, ca::io::reactor& r) noexcept -> void {

	_reactor = &r;
	_started = true;
	this->_resume(coroutine);
}

[[nodiscard]] auto ca::io::impl::async_state::enter(const ca::coroutine_handle<> coroutine, const ca::coroutine_handle<> caller, self& state) noexcept -> bool {

	_continuation = caller;
	        _root = state._root;
	     _started = true;
	     _entered = true;
	coroutine.resume();
	_entered = false;
	return !_done;
}

[[nodiscard]] auto ca::io::impl::async_state::finish(void) noexcept -> ca::coroutine_handle<> {

	_done = true;
	if (_entered)
		return ca::noop_coroutine();
	if (_continuation)
		return _continuation;
	if (_stops_reactor)
		_reactor->stop();
	return ca::noop_coroutine();
}

auto ca::io::impl::async_state::cancel(void) noexcept -> void {

	if (!_started || _done)
		return;
	_canceled = true;
	if (_running || _wait == nullptr)
		return;
	ca::io::impl::async_wait& wait = *_wait;
	wait._end();
	wait._fail(ca::errc::canceled);
	this->_resume(wait._coroutine);
}

auto ca::io::impl::async_state::_resume(const ca::coroutine_handle<> coroutine) noexcept -> void {

	_running = true;
	coroutine.resume();
	_running = false;
}


// -- WAIT -------------------------------------------------------------------

ca::io::impl::async_wait::async_wait(const int descriptor, const ca::u32 wanted, const bool timed, const ca::i64 nanoseconds) noexcept
: ca::io::impl::watch_node{&self::_on_event}, ca::io::impl::timer_node{&self::_on_deadline}, _chain{nullptr}, _coroutine{}, _nanoseconds{nanoseconds}, _descriptor{descriptor}, _wanted{wanted}, _ready{0U}, _failure{}, _watches{true}, _timed{timed}, _absolute{false}, _failed{false} {
}

ca::io::impl::async_wait::async_wait(const bool absolute, const ca::i64 nanoseconds) noexcept
: self{-1, ca::io::interest::none, true, nanoseconds} {

	 _watches = false;
	_absolute = absolute;
}

[[nodiscard]] auto ca::io::impl::async_wait::_outcome(void) const noexcept -> ca::result<ca::u32> {

	if (_failed) [[unlikely]]
		return ca::failure{_failure};
	return _ready;
}

[[nodiscard]] auto ca::io::impl::async_wait::_begin(ca::io::impl::async_state& state, const ca::coroutine_handle<> coroutine) noexcept -> bool {

	    _chain = state._root;
	_coroutine = coroutine;
	if (_chain->_canceled) [[unlikely]] {
		this->_fail(ca::errc::canceled);
		return false;
	}
	ca::io::reactor& r = *_chain->_reactor;
	if (_watches) {
		const auto watched = r.watch(*this, _descriptor, _wanted);
		if (!watched) [[unlikely]] {
			this->_fail(watched.error());
			return false;
		}
	}
	if (_timed && _absolute)
		r.schedule_at(*this, _nanoseconds);
	else if (_timed)
		r.schedule_after(*this, _nanoseconds);
	_chain->_wait = this;
	return true;
}

auto ca::io::impl::async_wait::_end(void) noexcept -> void {

	ca::io::reactor& r = *_chain->_reactor;
	if (this->is_watched())
		static_cast<void>(r.unwatch(*this));
	static_cast<void>(r.cancel(*this));
	_chain->_wait = nullptr;
}

auto ca::io::impl::async_wait::_fail(const ca::error error) noexcept -> void {

	_failure = error;
	 _failed = true;
}

auto ca::io::impl::async_wait::_on_event(ca::io::impl::watch_node& node, ca::io::reactor&, const ca::u32 events) noexcept -> void {

	self& wait = static_cast<self&>(node);
	constexpr ca::u32 both = ca::io::interest::readable | ca::io::interest::writable;
	constexpr ca::u32 failed = ca::sys::epoll_events::error | ca::sys::epoll_events::hangup;
	wait._ready = wait._wanted & ((events & failed) != 0U ? both : events & both);
	wait._end();
	wait._chain->_resume(wait._coroutine);
}

auto ca::io::impl::async_wait::_on_deadline(ca::io::impl::timer_node& node, ca::io::reactor&) noexcept -> void {

	self& wait = static_cast<self&>(node);
	wait._end();
	if (wait._watches)
		wait._fail(ca::errc::timed_out);
	wait._chain->_resume(wait._coroutine);
}
