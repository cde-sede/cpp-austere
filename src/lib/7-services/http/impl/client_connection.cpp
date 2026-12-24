#include "1-primitives/limits.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/numeric/min.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/read.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/net/send.hpp"
#include "3-system/net/set_socket_option.hpp"
#include "3-system/net/socket_error.hpp"
#include "3-system/net/socket_option.hpp"
#include "3-system/net/tcp_connect.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "5-collections/http/impl/h1_memory.hpp"
#include "5-collections/http/impl/head_writer.hpp"
#include "6-resources/io/interest.hpp"
#include "7-services/http/impl/client_connection.hpp"
#include "7-services/http/impl/client_core.hpp"


namespace {

	constexpr int SOCKET_FLAGS = ca::fs::cloexec_t::OPEN_VALUE | ca::fs::nonblock_t::OPEN_VALUE;
	constexpr ca::i64 NEVER = ca::limits<ca::i64>::max();
	constexpr ca::u32 MAX_FLUSHES = 16U;
	constexpr ca::usz ENDPOINT_TEXT = 24U;

	/* endpoint as an authority, without the port 80, over to. */
	[[nodiscard]] auto authority_of(const ca::sys::ipv4_endpoint endpoint, char (&to)[ENDPOINT_TEXT]) noexcept -> ca::sv::str {

		ca::http::impl::head_writer out{to, to + ENDPOINT_TEXT, true};
		for (ca::u32 i = 0U; i < 4U; ++i) {
			if (i != 0U)
				out.put(".");
			out.put_number(endpoint.octet(i));
		}
		if (endpoint.port() != 80U) {
			out.put(":");
			out.put_number(endpoint.port());
		}
		return ca::sv::str{to, static_cast<ca::usz>(out._at - to)};
	}

} // namespace


// -- LIFECYCLE --------------------------------------------------------------

ca::http::impl::client_connection::client_connection(ca::http::impl::client_core& client, void* const buffers, const ca::sys::ipv4_endpoint endpoint, const ca::u32 slot) noexcept
: _client{&client}, _call{nullptr}, _engine{ca::http::impl::h1_client_core_over(buffers, client.options().limits)}, _endpoint{endpoint}, _due{NEVER}, _broken{}, _fd{-1}, _slot{slot}, _waits{wait::nothing}, _connecting{false}, _reused{false}, _hung{false}, _advancing{false}, _called{false}, _progressed{false} {
}

[[nodiscard]] auto ca::http::impl::client_connection::open(void) noexcept -> ca::result<void> {

	const auto made = ca::sys::tcp_connect(_endpoint, SOCKET_FLAGS);
	if (!made) [[unlikely]]
		return made.propagate();
	        _fd = *made;
	_connecting = true;
	    _reused = false;
	      _hung = false;
	    _broken = ca::error{};
	(void)ca::sys::set_socket_option(_fd, ca::sys::socket_option::no_delay, true);
	return _client->reactor().watch(*this, _fd, ca::io::interest::writable);
}

auto ca::http::impl::client_connection::close(void) noexcept -> void {

	(void)_client->reactor().cancel(*this);
	if (this->is_watched())
		(void)_client->reactor().unwatch(*this);
	if (_fd != -1)
		(void)ca::sys::close(_fd);
	_fd = -1;
}

auto ca::http::impl::client_connection::end(const ca::error why) noexcept -> void {

	if (_call != nullptr)
		this->_end_call(ca::failure{why});
	else
		_client->release(*this);
}


// -- CALLS ------------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::client_connection::is_fresh(void) noexcept -> bool {

	this->_read();
	return this->is_ready();
}

[[nodiscard]] auto ca::http::impl::client_connection::take(ca::http::call& c, const ca::http::outgoing_request& request) noexcept -> ca::result<void> {

	const auto written = this->_write_request(c, request);
	if (!written) [[unlikely]] {
		this->_free_tail(c);
		if (!_engine.is_ready())
			_engine.abandon();
		return written.propagate();
	}
	        _call = &c;
	c._connection = this;
	this->_call_soon();
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::client_connection::_write_request(ca::http::call& c, const ca::http::outgoing_request& request) noexcept -> ca::result<void> {

	if (request.streamed ? !request.body.empty() : request.length.has_value()) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	char text[ENDPOINT_TEXT];
	const ca::sv::str authority = request.authority.empty() ? authority_of(_endpoint, text) : request.authority;
	const auto stream = _engine.begin(request.method, request.target, authority, request.fields, request.streamed ? request.length : ca::optional<ca::u64>{request.body.size()});
	if (!stream) [[unlikely]]
		return stream.propagate();
	    c._stream = *stream;
	c._wants_room = request.streamed;
	if (request.streamed)
		return ca::result<void>{};

	const auto sent = _engine.send(c._stream, request.body);
	if (!sent) [[unlikely]]
		return sent.propagate();
	const ca::sv::str rest = request.body.without_prefix(*sent);
	if (rest.empty())
		return _engine.finish(c._stream);
	const auto block = _client->table()._allocate(*_client, rest.size(), 1U);
	if (!block) [[unlikely]]
		return block.propagate();
	     c._tail = static_cast<char*>(block->data());
	c._tail_size = rest.size();
	  c._tail_at = 0U;
	 c._has_tail = true;
	ca::copy_bytes(c._tail, rest.data(), rest.size());
	return ca::result<void>{};
}

/* The call is over. The connection waits for another one, or goes, before the handler is told:
   on_close may start a call that takes it, or end the client's idle ones. */
auto ca::http::impl::client_connection::_end_call(const ca::result<void>& done) noexcept -> void {

	ca::http::impl::client_core& client = *_client;
	ca::http::call& c = *_call;
	this->_free_tail(c);
	c._connection = nullptr;
	        _call = nullptr;
	   _advancing = false;
	if (done && _engine.is_ready() && !_hung && client.keeps_connections()) {
		_reused = true;
		this->_wait();
	}
	else
		client.release(*this);
	client.end_call(c, done);
}

auto ca::http::impl::client_connection::_free_tail(ca::http::call& c) noexcept -> void {

	if (!c._has_tail)
		return;
	_client->table()._deallocate(*_client, ca::allocation{c._tail, c._tail_size}, 1U);
	c._has_tail = false;
}


// -- REACTOR HANDLERS -------------------------------------------------------

auto ca::http::impl::client_connection::on_readable(ca::io::reactor&) noexcept -> void {

	this->_read();
	if (_call != nullptr)
		this->_advance();
	else if (_engine.is_finished())
		_client->release(*this);
}

auto ca::http::impl::client_connection::on_writable(ca::io::reactor&) noexcept -> void {

	if (_connecting) {
		const auto connected = ca::sys::socket_error(_fd);
		if (!connected) {
			this->_end_call(connected);
			return;
		}
		_connecting = false;
		_progressed = true;
	}
	this->_advance();
}

/* The peer is gone, but what it sent before may still be read. */
auto ca::http::impl::client_connection::on_hangup(ca::io::reactor&) noexcept -> void {

	if (_call == nullptr) {
		_client->release(*this);
		return;
	}
	if (_connecting) {
		const auto connected = ca::sys::socket_error(_fd);
		if (!connected) {
			this->_end_call(connected);
			return;
		}
		_connecting = false;
	}
	this->_hang();
	this->_advance();
}

auto ca::http::impl::client_connection::on_timer(ca::io::reactor& r) noexcept -> void {

	if (_called) {
		_called = false;
		if (_call != nullptr) {
			this->_advance();
			return;
		}
	}
	if (ca::sys::now(ca::sys::clock::monotonic) >= _due)
		this->end(ca::errc::timed_out);
	else if (_due != NEVER)
		r.schedule_at(*this, _due);
}


// -- ADVANCING --------------------------------------------------------------

/* Goes on until everything waits for the peer, the handler or time, or for the other connections
   to have their turn; the call is over or the connection gone after, maybe. */
auto ca::http::impl::client_connection::_advance(void) noexcept -> void {

	_advancing = true;
	ca::u32 flushes = 0U;
	while (flushes < MAX_FLUSHES) {
		this->_continue();
		if (_call->_aborted) {
			this->_end_call(ca::failure{_call->_why});
			return;
		}
		if (_reused && _engine.input_ended() && _engine.can_replay()) {
			const auto reopened = this->_reopen();
			if (!reopened) [[unlikely]] {
				this->_end_call(reopened);
				return;
			}
		}
		const auto event = _engine.next_event();
		if (!event) {
			const bool left = event.error() == ca::errc::connection_reset && _broken != ca::error{};
			this->_end_call(ca::failure{left ? _broken : event.error()});
			return;
		}
		if (*event) {
			this->_dispatch_event(**event);
			if (!_call->_aborted && (*event)->kind() == ca::http::response_event_kind::end) {
				this->_end_call(ca::result<void>{});
				return;
			}
			continue;
		}
		if (_hung && _engine.wants_input()) {
			this->_read();
			continue;
		}
		if (_connecting || _engine.output().empty() || !this->_flush())
			break;
		++flushes;
	}
	_advancing = false;
	if (flushes == MAX_FLUSHES)
		this->_call_soon();
	this->_wait();
}

/* The rest of a body given whole, or the callback the handler of a streamed one waits for. */
auto ca::http::impl::client_connection::_continue(void) noexcept -> void {

	ca::http::call& c = *_call;
	if (c._aborted)
		return;
	if (c._has_tail) {
		const auto sent = _engine.send(c._stream, ca::span<const char>{c._tail + c._tail_at, c._tail_size - c._tail_at}.bytes());
		c._tail_at += sent.value_or(0U);
		if (c._tail_at != c._tail_size)
			return;
		this->_free_tail(c);
		this->_check(_engine.finish(c._stream));
	}
	else if (c._wants_room && _engine.sendable() != 0U) {
		c._wants_room = false;
		this->_check(_client->table()._on_writable(c._handler, c));
	}
}

auto ca::http::impl::client_connection::_dispatch_event(const ca::http::response_event& event) noexcept -> void {

	ca::http::call& c = *_call;
	const ca::http::impl::call_table& table = _client->table();
	switch (event.kind()) {
	case ca::http::response_event_kind::response:
		this->_check(table._on_response(c._handler, c));
		return;
	case ca::http::response_event_kind::body:
		this->_check(table._on_body(c._handler, c, event.body()));
		return;
	case ca::http::response_event_kind::end:
		this->_check(table._on_body_end(c._handler, c));
		return;
	}
}

/* A callback that fails gives the call up. */
auto ca::http::impl::client_connection::_check(const ca::result<void>& done) noexcept -> void {
	if (!done) [[unlikely]]
		this->abort(done.error());
}


// -- BYTES ------------------------------------------------------------------

/* Reads what the socket has into the engine. */
auto ca::http::impl::client_connection::_read(void) noexcept -> void {

	const ca::span<char> window = _engine.input_window();
	if (window.empty())
		return;
	const auto got = ca::sys::read(_fd, window.writable_bytes());
	if (!got) {
		if (got.error() == ca::errc::try_again && !_hung)
			return;
		if (got.error() != ca::errc::try_again)
			_broken = got.error();
		_engine.receive_end();
		return;
	}
	_progressed = true;
	if (*got == 0U)
		_engine.receive_end();
	_engine.received(*got);
}

/* Sends what is out; false when the socket takes no more. One the peer closed takes nothing ever,
   but the peer may have answered before: that is still read. */
[[nodiscard]] auto ca::http::impl::client_connection::_flush(void) noexcept -> bool {

	const auto sent = ca::sys::send(_fd, _engine.output().bytes());
	if (sent) {
		_engine.sent(*sent);
		_progressed = true;
		return true;
	}
	if (sent.error() == ca::errc::try_again)
		return false;
	if (!_reused || !_engine.can_replay())
		_engine.stop_sending();
	else
		_engine.receive_end();
	this->_hang();
	return true;
}

/* Has _advance read what is left by itself: a socket that hung up is always ready, so watching it
   while the handler holds bytes would spin. */
auto ca::http::impl::client_connection::_hang(void) noexcept -> void {

	_hung = true;
	if (this->is_watched())
		(void)_client->reactor().unwatch(*this);
}

/* Starts the request over on a new socket. */
[[nodiscard]] auto ca::http::impl::client_connection::_reopen(void) noexcept -> ca::result<void> {

	this->close();
	_called = false;
	_engine.replay();
	return this->open();
}


// -- WAITING ----------------------------------------------------------------

/* Has _advance run soon, for a call made outside of it. */
auto ca::http::impl::client_connection::_call_soon(void) noexcept -> void {

	if (_advancing || _called)
		return;
	_called = true;
	_client->reactor().schedule_at(*this, 0);
}

/* Sets the interest and the timer by what is waited for. The timer is left where it is when it comes
   earlier than due: on_timer puts it off then. */
auto ca::http::impl::client_connection::_wait(void) noexcept -> void {

	const bool writes = _connecting || !_engine.output().empty();
	const ca::u32 interest = (!_connecting && _engine.wants_input() ? ca::io::interest::readable : ca::io::interest::none) | (writes ? ca::io::interest::writable : ca::io::interest::none);
	if (!_hung) {
		const auto changed = _client->reactor().change(*this, interest);
		if (!changed) [[unlikely]] {
			this->end(changed.error());
			return;
		}
	}

	const ca::http::client_options& options = _client->options();
	wait what = wait::nothing;
	ca::i64 delay = -1;
	if (_call == nullptr) {
		 what = wait::next_call;
		delay = options.idle_timeout;
	}
	else if (_connecting) {
		 what = wait::connection;
		delay = options.connect_timeout;
	}
	else if (writes) {
		 what = wait::writer;
		delay = options.write_timeout;
	}
	else if (_engine.has_response()) {
		if (_engine.wants_input()) {
			 what = wait::body;
			delay = options.body_timeout;
		}
	}
	else if (_engine.request_done()) {
		 what = wait::head;
		delay = options.response_timeout;
	}
	if (what != _waits || (_progressed && what != wait::head))
		_due = what == wait::nothing ? NEVER : ca::http::impl::client_core::after(delay);
	if (_call != nullptr)
		_due = ca::min(_due, _call->_deadline);
	     _waits = what;
	_progressed = false;
	if (_due != NEVER && !_called && (!this->is_scheduled() || this->deadline() > _due))
		_client->reactor().schedule_at(*this, _due);
}


// -- CALL -------------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::client_connection::send(const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	if (_call->_has_tail) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	const auto sent = _engine.send(_call->_stream, bytes);
	if (sent) {
		_call->_wants_room = *sent < bytes.size();
		this->_call_soon();
	}
	return sent;
}

[[nodiscard]] auto ca::http::impl::client_connection::finish(void) noexcept -> ca::result<void> {

	if (_call->_has_tail) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	const auto done = _engine.finish(_call->_stream);
	if (done) {
		_call->_wants_room = false;
		this->_call_soon();
	}
	return done;
}

[[nodiscard]] auto ca::http::impl::client_connection::consume(const ca::usz count) noexcept -> ca::result<void> {

	const auto done = _engine.consume(_call->_stream, count);
	if (done)
		this->_call_soon();
	return done;
}

auto ca::http::impl::client_connection::abort(const ca::error why) noexcept -> void {

	if (_call->_aborted)
		return;
	_call->_aborted = true;
	    _call->_why = why;
	this->_call_soon();
}
