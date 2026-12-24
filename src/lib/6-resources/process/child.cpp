#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/impl/access.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/process/kill.hpp"
#include "3-system/process/pidfd_open.hpp"
#include "3-system/process/pidfd_send_signal.hpp"
#include "3-system/process/try_waitpid.hpp"
#include "3-system/process/waitpid.hpp"
#include "6-resources/process/child.hpp"


ca::process::child::child(const ca::i32 id, ca::fs::descriptor&& in, ca::fs::descriptor&& out, ca::fs::descriptor&& err, ca::fs::descriptor&& exit) noexcept
: _id{id}, _state{ca::process::impl::child_state::running}, _status{id, false, 0}, _in{ca::move(in)}, _out{ca::move(out)}, _err{ca::move(err)}, _exit{ca::move(exit)} {
}

ca::process::child::child(void) noexcept
: _id{0}, _state{ca::process::impl::child_state::absent}, _status{0, false, 0}, _in{ca::fs::descriptor::adopt(-1)}, _out{ca::fs::descriptor::adopt(-1)}, _err{ca::fs::descriptor::adopt(-1)}, _exit{ca::fs::descriptor::adopt(-1)} {
}

ca::process::child::child(self&& other) noexcept
: _id{ca::exchange(other._id, 0)}, _state{ca::exchange(other._state, ca::process::impl::child_state::absent)}, _status{other._status}, _in{ca::move(other._in)}, _out{ca::move(other._out)}, _err{ca::move(other._err)}, _exit{ca::move(other._exit)} {
}

auto ca::process::child::operator=(self&& other) noexcept -> self& {

	if (this == &other)
		return *this;
	if (_state != ca::process::impl::child_state::absent) [[unlikely]]
		ca::impl::assigned_over_an_uncleaned_object();
	    _id = ca::exchange(other._id, 0);
	 _state = ca::exchange(other._state, ca::process::impl::child_state::absent);
	_status = other._status;
	    _in = ca::move(other._in);
	   _out = ca::move(other._out);
	   _err = ca::move(other._err);
	  _exit = ca::move(other._exit);
	return *this;
}

[[nodiscard]] auto ca::process::child::exit_descriptor(void) noexcept -> ca::result<int> {

	if (_exit.is_open())
		return _exit.native();
	if (_state != ca::process::impl::child_state::running) [[unlikely]]
		return ca::failure{ca::errc::no_child};
	const auto opened = ca::sys::pidfd_open(_id);
	if (!opened) [[unlikely]]
		return opened.propagate();
	_exit = ca::fs::descriptor::adopt(*opened);
	return *opened;
}

[[nodiscard]] auto ca::process::child::wait(void) noexcept -> ca::result<ca::sys::wait_status> {

	if (_state == ca::process::impl::child_state::reaped)
		return _status;
	if (_state != ca::process::impl::child_state::running) [[unlikely]]
		return ca::failure{ca::errc::no_child};
	const auto closed = _in.cleanup();
	const auto ended = ca::sys::waitpid(_id);
	if (!ended) [[unlikely]] {
		if (ended.error() == ca::errc::no_child)
			_state = ca::process::impl::child_state::lost;
		return ended.propagate();
	}
	_status = *ended;
	 _state = ca::process::impl::child_state::reaped;
	if (!closed) [[unlikely]]
		return closed.propagate();
	return _status;
}

[[nodiscard]] auto ca::process::child::try_wait(void) noexcept -> ca::result<ca::optional<ca::sys::wait_status>> {

	if (_state == ca::process::impl::child_state::reaped)
		return ca::optional<ca::sys::wait_status>{_status};
	if (_state != ca::process::impl::child_state::running) [[unlikely]]
		return ca::failure{ca::errc::no_child};
	const auto ended = ca::sys::try_waitpid(_id);
	if (!ended) [[unlikely]] {
		if (ended.error() == ca::errc::no_child)
			_state = ca::process::impl::child_state::lost;
		return ended.propagate();
	}
	const auto& status = *ended;
	if (!status)
		return ca::optional<ca::sys::wait_status>{};
	_status = *status;
	 _state = ca::process::impl::child_state::reaped;
	return ca::optional<ca::sys::wait_status>{_status};
}

[[nodiscard]] auto ca::process::child::kill(const int signal) noexcept -> ca::result<void> {

	if (_state != ca::process::impl::child_state::running) [[unlikely]]
		return ca::failure{ca::errc::no_process};
	if (_exit.is_open())
		return ca::sys::pidfd_send_signal(_exit.native(), signal);
	return ca::sys::kill(_id, signal);
}

[[nodiscard]] auto ca::process::child::detach(void) noexcept -> ca::result<ca::i32> {

	if (_state != ca::process::impl::child_state::running) [[unlikely]]
		return ca::failure{ca::errc::no_child};
	const ca::i32 id = _id;
	const auto closed = this->_close();
	if (!closed) [[unlikely]]
		return closed.propagate();
	return id;
}

[[nodiscard]] auto ca::process::child::cleanup(void) noexcept -> ca::result<void> {

	if (_state == ca::process::impl::child_state::absent)
		return ca::result<void>{};
	if (_state == ca::process::impl::child_state::running) {
		const auto ended = this->try_wait();
		if (!ended && ended.error() != ca::errc::no_child) [[unlikely]]
			return ended.propagate();
		if (_state == ca::process::impl::child_state::running)
			return ca::failure{ca::errc::busy};
		if (!ended) [[unlikely]] {
			static_cast<void>(this->_close());
			return ended.propagate();
		}
	}
	return this->_close();
}

[[nodiscard]] auto ca::process::child::_close(void) noexcept -> ca::result<void> {

	   _id = 0;
	_state = ca::process::impl::child_state::absent;
	ca::result<void> first{};
	for (ca::fs::descriptor* const descriptor : {&_in, &_out, &_err, &_exit}) {
		auto closed = descriptor->cleanup();
		if (!closed && first) [[unlikely]]
			first = closed;
	}
	return first;
}
