#include "1-primitives/limits.hpp"
#include "1-primitives/memory/compare_bytes.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/memory/placement_new.hpp"
#include "1-primitives/numeric/align_up.hpp"
#include "1-primitives/numeric/max.hpp"
#include "1-primitives/numeric/min.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/read.hpp"
#include "3-system/net/send.hpp"
#include "3-system/net/shutdown.hpp"
#include "3-system/net/shutdown_side.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "5-collections/http/impl/h1_memory.hpp"
#include "5-collections/http/impl/h2_codes.hpp"
#include "5-collections/http/status_of.hpp"
#include "6-resources/io/interest.hpp"
#include "7-services/http/impl/connection.hpp"
#include "7-services/http/impl/server_core.hpp"


namespace {

	constexpr ca::i64 NEVER = ca::limits<ca::i64>::max();
	constexpr ca::u32 MAX_FLUSHES = 16U;

	[[nodiscard]] auto stream_alignment(const ca::http::impl::service_table& table) noexcept -> ca::usz {
		return ca::max(ca::max(alignof(ca::http::impl::h2_core), alignof(ca::http::exchange)), table._handler_alignment);
	}

	/* What an HTTP/2 engine takes beside the buffers it shares. */
	[[nodiscard]] auto upgrade_size(const ca::http::engine_limits& limits) noexcept -> ca::usz {
		return sizeof(ca::http::impl::h2_core) + ca::http::impl::h2_core::own_memory(limits);
	}

	[[nodiscard]] auto now(void) noexcept -> ca::i64 {
		return ca::sys::now(ca::sys::clock::monotonic);
	}

	[[nodiscard]] auto after(const ca::i64 delay) noexcept -> ca::i64 {

		const ca::i64 at = now();
		return delay < 0 || delay > NEVER - at ? NEVER : at + delay;
	}

} // namespace


// -- LIFECYCLE --------------------------------------------------------------

ca::http::impl::connection::connection(ca::http::impl::server_core& server, void* const handler, void* const buffers, ca::tls::impl::engine_core* const tls, const int fd, const ca::u32 slot, const ca::u32 serial) noexcept
: _server{&server}, _handler{handler}, _exchange{this, handler, 0U}, _engine{ca::http::impl::h1_core_over(buffers, server.options().limits)}, _tls{tls}, _buffers{buffers}, _due{NEVER}, _timed{0U}, _turn{0U}, _fd{fd}, _slot{slot}, _serial{serial}, _waits{wait::nothing}, _undecided{server.options().http2}, _advancing{false}, _called{false}, _progressed{false} {
}

[[nodiscard]] auto ca::http::impl::connection::start(void) noexcept -> ca::result<void> {

	const auto watched = this->reactor().watch(*this, _fd, ca::io::interest::readable);
	if (!watched) [[unlikely]]
		return watched.propagate();
	this->_wait();
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::connection::reactor(void) const noexcept -> ca::io::reactor& {
	return _server->reactor();
}

auto ca::http::impl::connection::end(const ca::http::exchange_end why) noexcept -> void {

	_advancing = true;
	this->_close_all(why);
	ca::http::impl::h2_core* const h2 = _engine.h2();
	if (h2 != nullptr) {
		ca::destroy_at(h2);
		self::_deallocate(this, h2, upgrade_size(_server->options().limits));
	}
	(void)this->reactor().cancel(*this);
	if (this->is_watched())
		(void)this->reactor().unwatch(*this);
	(void)ca::sys::close(_fd);
	if (_tls != nullptr) {
		_tls->cleanup();
		ca::destroy_at(_tls);
	}
	_server->release(*this);
}

auto ca::http::impl::connection::close_after(void) noexcept -> void {

	_engine.close_after();
	if (!_advancing)
		this->_call_soon();
}


// -- REACTOR HANDLERS -------------------------------------------------------

auto ca::http::impl::connection::on_readable(ca::io::reactor&) noexcept -> void {

	if (_waits == wait::goodbye) {
		char dropped[4096];
		const auto got = ca::sys::read(_fd, dropped);
		if (got ? *got == 0U : got.error() != ca::errc::try_again)
			this->end(ca::http::exchange_end::peer_closed);
		return;
	}
	if (this->_read())
		this->_advance();
}

auto ca::http::impl::connection::on_writable(ca::io::reactor&) noexcept -> void {
	this->_advance();
}

auto ca::http::impl::connection::on_hangup(ca::io::reactor&) noexcept -> void {
	this->end(ca::http::exchange_end::peer_closed);
}

auto ca::http::impl::connection::on_timer(ca::io::reactor& r) noexcept -> void {

	if (_called) {
		_called = false;
		if (_waits != wait::goodbye) {
			this->_advance();
			return;
		}
	}
	if (now() < _due) {
		if (_due != NEVER)
			r.schedule_at(*this, _due);
		return;
	}
	if (_waits != wait::head && _waits != wait::body) {
		this->end(ca::http::exchange_end::timed_out);
		return;
	}
	if (_tls != nullptr && !_tls->is_established()) {
		this->end(ca::http::exchange_end::timed_out);
		return;
	}
	_undecided = false;
	_engine.refuse(408U);
	if (_engine.h2() == nullptr)
		this->_close_all(ca::http::exchange_end::timed_out);
	for (ca::usz i = this->_count(); i != 0U; --i) {
		ca::http::exchange& x = this->_at(i - 1U);
		if (_engine.h2() != nullptr && _engine.h2()->is_over(x._stream))
			this->_close(x, ca::http::exchange_end::timed_out);
	}
	this->_advance();
}


// -- ADVANCING --------------------------------------------------------------

/* Goes on until everything waits for the peer, a handler or time, or for the other connections
   to have their turn; the connection may be gone after. */
auto ca::http::impl::connection::_advance(void) noexcept -> void {

	_advancing = true;
	ca::u32 flushes = 0U;
	while (flushes < MAX_FLUSHES) {
		this->_settle();
		if (_engine.h2() == nullptr && _exchange._open && _exchange._aborted) {
			this->end(ca::http::exchange_end::aborted);
			return;
		}
		if (_tls != nullptr && !this->_decrypt()) {
			this->_close_all(ca::http::exchange_end::aborted);
			(void)ca::sys::send(_fd, _tls->output());
			_advancing = false;
			this->_say_goodbye();
			return;
		}
		if (_undecided && !this->_choose_protocol()) {
			this->end(ca::http::exchange_end::aborted);
			return;
		}
		if (!_undecided) {
			const auto event = _engine.next_event();
			if (event && *event) {
				this->_dispatch_event(**event);
				continue;
			}
			if (!event)
				this->_close_all(ca::http::exchange_end::refused);
		}
		if (_tls != nullptr) {
			if (!_tls->plaintext().empty() && _engine.wants_input())
				continue;
			if (_engine.is_finished())
				_tls->close();
		}
		if (this->_can_continue())
			continue;
		if (!this->_has_output())
			break;
		const auto sent = this->_flush();
		if (!sent) {
			this->end(ca::http::exchange_end::peer_closed);
			return;
		}
		if (*sent == 0U)
			break;
		_progressed = true;
		++flushes;
	}
	_advancing = false;
	if (flushes == MAX_FLUSHES)
		this->_call_soon();
	if (_engine.is_finished() && !this->_has_output())
		this->_say_goodbye();
	else
		this->_wait();
}


// -- PROTOCOL ---------------------------------------------------------------

/* Finds out which protocol the peer speaks, from TLS or its first bytes; _undecided until it can
   tell. False without memory for it. */
[[nodiscard]] auto ca::http::impl::connection::_choose_protocol(void) noexcept -> bool {

	const ca::span<const char> held = _engine.h1().unread();
	const ca::usz size = ca::min(held.size(), ca::http::impl::H2_PREFACE_SIZE);
	const bool agreed = _tls != nullptr && _tls->is_established() && _tls->protocol() == "h2";
	const bool starts = ca::compare_bytes(held.data(), ca::http::impl::H2_PREFACE, size) == 0;
	if (agreed || (starts && size == ca::http::impl::H2_PREFACE_SIZE)) {
		_undecided = false;
		return this->_upgrade();
	}
	_undecided = starts && !_engine.input_ended() && (size != 0U || _tls == nullptr || !_tls->is_established());
	return true;
}

/* Puts an HTTP/2 engine over the buffers of the HTTP/1 one, and what that one received in it. */
[[nodiscard]] auto ca::http::impl::connection::_upgrade(void) noexcept -> bool {

	const ca::http::engine_limits& limits = _server->options().limits;
	const ca::http::impl::service_table& table = _server->table();
	void* const block = self::_allocate(this, upgrade_size(limits));
	if (block == nullptr) [[unlikely]]
		return false;
	ca::usz extra = sizeof(ca::http::exchange);
	(void)ca::align_up(extra, table._handler_alignment);
	const ca::http::impl::stream_memory memory{this, &self::_allocate, &self::_deallocate, extra + table._handler_size, stream_alignment(table)};
	ca::http::field* const fields = static_cast<ca::http::field*>(_buffers);
	char* const text = reinterpret_cast<char*>(fields + limits.max_fields);
	const ca::span<const char> held = _engine.h1().unread();
	ca::http::impl::h2_core* const made = static_cast<ca::http::impl::h2_core*>(block);
	ca::construct_at(made, static_cast<char*>(block) + sizeof(ca::http::impl::h2_core), fields, text, text + limits.max_head + limits.input_buffer, limits, memory);
	ca::copy_bytes(made->input_window().data(), held.data(), held.size());
	made->received(held.size());
	if (_engine.input_ended())
		made->receive_end();
	_engine.upgrade(made);
	return true;
}

[[nodiscard]] auto ca::http::impl::connection::_allocate(void* const connection, const ca::usz size) noexcept -> void* {

	ca::http::impl::server_core& server = *static_cast<self*>(connection)->_server;
	const auto block = server.table()._allocate(server, size, stream_alignment(server.table()));
	return block ? block->data() : nullptr;
}

auto ca::http::impl::connection::_deallocate(void* const connection, void* const block, const ca::usz size) noexcept -> void {

	ca::http::impl::server_core& server = *static_cast<self*>(connection)->_server;
	server.table()._deallocate(server, ca::allocation{block, size}, stream_alignment(server.table()));
}


// -- BYTES ------------------------------------------------------------------

/* Reads what the socket has into the engine it is for; false when there is nothing to go on with,
   the connection then maybe gone. */
[[nodiscard]] auto ca::http::impl::connection::_read(void) noexcept -> bool {

	const ca::span<ca::byte> window = _tls != nullptr ? _tls->input_window() : _engine.input_window().writable_bytes();
	if (window.empty())
		return true;
	const auto got = ca::sys::read(_fd, window);
	if (!got) {
		if (got.error() != ca::errc::try_again)
			this->end(ca::http::exchange_end::peer_closed);
		return false;
	}
	_progressed = true;
	if (_tls != nullptr) {
		if (*got == 0U)
			_tls->receive_end();
		_tls->received(*got);
		return true;
	}
	if (*got == 0U)
		_engine.receive_end();
	_engine.received(*got);
	return true;
}

/* Hands the engine the plaintext it has room for; false when the TLS connection failed. */
[[nodiscard]] auto ca::http::impl::connection::_decrypt(void) noexcept -> bool {

	for (;;) {
		if (!_tls->advance())
			return false;
		const ca::span<const ca::byte> text = _tls->plaintext();
		if (text.empty())
			break;
		const ca::span<char> window = _engine.input_window();
		const ca::usz count = ca::min(window.size(), text.size());
		if (count == 0U)
			return true;
		ca::copy_bytes(window.data(), text.data(), count);
		_engine.received(count);
		_tls->consume(count);
	}
	if (_tls->input_ended() && !_engine.input_ended())
		_engine.receive_end();
	return true;
}

[[nodiscard]] auto ca::http::impl::connection::_has_output(void) const noexcept -> bool {
	return !_engine.output().empty() || (_tls != nullptr && !_tls->output().empty());
}

/* Plaintext the engine has no room for holds the peer back as a full engine does. */
[[nodiscard]] auto ca::http::impl::connection::_wants_input(void) const noexcept -> bool {
	return _engine.wants_input() && (_tls == nullptr || _tls->plaintext().empty());
}

/* Sends what is out, and returns how much went: nothing when the socket takes no more. */
[[nodiscard]] auto ca::http::impl::connection::_flush(void) noexcept -> ca::result<ca::usz> {

	if (_tls != nullptr)
		_engine.sent(_tls->send(_engine.output().bytes()));
	const auto sent = ca::sys::send(_fd, _tls != nullptr ? _tls->output() : _engine.output().bytes());
	if (!sent)
		return sent.error() == ca::errc::try_again ? ca::result<ca::usz>{0U} : sent;
	if (_tls != nullptr)
		_tls->sent(*sent);
	else
		_engine.sent(*sent);
	return sent;
}


// -- EXCHANGES --------------------------------------------------------------

/* How many exchanges are open, and the index-th; closing one may move the last to its index. */
[[nodiscard]] auto ca::http::impl::connection::_count(void) const noexcept -> ca::usz {
	return _engine.h2() != nullptr ? _engine.h2()->count() : (_exchange._open ? 1U : 0U);
}

[[nodiscard]] auto ca::http::impl::connection::_at(const ca::usz index) noexcept -> ca::http::exchange& {
	return _engine.h2() != nullptr ? *static_cast<ca::http::exchange*>(_engine.h2()->stream(index)._extra) : _exchange;
}

[[nodiscard]] auto ca::http::impl::connection::exchange_of(const ca::u64 stream) noexcept -> ca::http::exchange* {

	if (_engine.h2() == nullptr)
		return _exchange._open && _exchange._stream == stream ? &_exchange : nullptr;
	const ca::http::impl::h2_stream* const found = _engine.h2()->find(stream);
	return found != nullptr ? static_cast<ca::http::exchange*>(found->_extra) : nullptr;
}

/* Does what the handlers left to do, each exchange going first in turn, then ends those that are
   done. */
auto ca::http::impl::connection::_settle(void) noexcept -> void {

	const ca::usz count = this->_count();
	if (count == 0U)
		return;
	++_turn;
	for (ca::usz i = 0U; i < count; ++i)
		this->_continue(this->_at((_turn + i) % count));
	this->_sweep();
}

/* Whether _continue would do something: what the peer sent last may have made room for more. */
[[nodiscard]] auto ca::http::impl::connection::_can_continue(void) noexcept -> bool {

	if (_engine.h2() == nullptr)
		return false;
	for (ca::usz i = 0U; i < this->_count(); ++i) {
		const ca::http::exchange& x = this->_at(i);
		if ((x._has_tail || x._wants_room) && !x._aborted && _engine.sendable(x._stream) != 0U)
			return true;
	}
	return false;
}

/* The rest of a response, or the callback a handler waits for. */
auto ca::http::impl::connection::_continue(ca::http::exchange& x) noexcept -> void {

	if (x._aborted)
		return;
	if (x._has_tail) {
		const auto sent = _engine.send(x._stream, ca::span<const char>{x._tail + x._tail_at, x._tail_size - x._tail_at}.bytes());
		x._tail_at += sent.value_or(0U);
		if (x._tail_at != x._tail_size)
			return;
		this->_free_tail(x);
		x._aborted = !_engine.finish(x._stream);
	}
	else if (x._wants_room && !_engine.response_done(x._stream) && _engine.sendable(x._stream) != 0U) {
		x._wants_room = false;
		this->_check(x, _server->table()._on_writable(x._handler, x));
	}
}

/* Ends the exchanges that are done. One given up ends the connection in HTTP/1, which _advance
   sees to; in HTTP/2 the peer is told, once there is room. */
auto ca::http::impl::connection::_sweep(void) noexcept -> void {
	for (ca::usz i = this->_count(); i != 0U; --i) {
		ca::http::exchange& x = this->_at(i - 1U);
		if (x._aborted) {
			if (_engine.h2() != nullptr && _engine.h2()->reset(x._stream))
				this->_close(x, ca::http::exchange_end::aborted);
		}
		else if (!x._has_tail && _engine.response_done(x._stream))
			this->_close(x, ca::http::exchange_end::completed);
	}
}

auto ca::http::impl::connection::_open(const ca::u64 stream) noexcept -> ca::http::exchange& {

	void* at = &_exchange;
	void* handler = _handler;
	if (_engine.h2() != nullptr) {
		at = _engine.h2()->find(stream)->_extra;
		ca::usz offset = sizeof(ca::http::exchange);
		(void)ca::align_up(offset, _server->table()._handler_alignment);
		handler = static_cast<char*>(at) + offset;
	}
	ca::http::exchange& x = *::new (at, ca::impl::placement{}) ca::http::exchange{this, handler, stream};
	_server->table()._open(*_server, handler);
	x._open = true;
	return x;
}

auto ca::http::impl::connection::_dispatch_event(const ca::http::event& event) noexcept -> void {

	if (event.kind() == ca::http::event_kind::request) {
		ca::http::exchange& opened = this->_open(event.stream());
		this->_check(opened, _server->table()._on_request(opened._handler, opened));
		return;
	}
	ca::http::exchange& x = *this->exchange_of(event.stream());
	switch (event.kind()) {
	case ca::http::event_kind::request:
		return;
	case ca::http::event_kind::body:
		if (x._has_tail || x._aborted)
			(void)_engine.consume(event.stream(), event.body().size());
		else
			this->_check(x, _server->table()._on_body(x._handler, x, event.body()));
		return;
	case ca::http::event_kind::end:
		if (!x._has_tail && !x._aborted)
			this->_check(x, _server->table()._on_body_end(x._handler, x));
		return;
	case ca::http::event_kind::cancelled:
		this->_close(x, ca::http::exchange_end::peer_closed);
		return;
	case ca::http::event_kind::refused:
		this->_close(x, ca::http::exchange_end::refused);
		return;
	}
}

/* Turns the failure of a callback into an answer, or the end of the exchange. */
auto ca::http::impl::connection::_check(ca::http::exchange& x, const ca::result<void>& done) noexcept -> void {

	if (done || x._aborted) [[likely]]
		return;
	if (_engine.response_begun(x._stream)) {
		x._aborted = true;
		return;
	}
	const auto answered = _engine.respond(x._stream, ca::http::status_of(done.error()), ca::borrowed_slice<const ca::http::field>{}, ca::span<const ca::byte>{}, _server->date_text());
	x._aborted = !answered;
}

/* Tells the handler, and forgets the exchange: with HTTP/2 its memory is gone after. */
auto ca::http::impl::connection::_close(ca::http::exchange& x, const ca::http::exchange_end why) noexcept -> void {

	this->_free_tail(x);
	const ca::u64 stream = x._stream;
	_server->table()._on_close(x._handler, why);
	x._open = false;
	if (_engine.h2() != nullptr)
		_engine.h2()->release(stream);
}

auto ca::http::impl::connection::_close_all(const ca::http::exchange_end why) noexcept -> void {
	while (this->_count() != 0U)
		this->_close(this->_at(this->_count() - 1U), why);
}

auto ca::http::impl::connection::_free_tail(ca::http::exchange& x) noexcept -> void {

	if (!x._has_tail)
		return;
	_server->table()._deallocate(*_server, ca::allocation{x._tail, x._tail_size}, 1U);
	x._has_tail = false;
}


// -- WAITING ----------------------------------------------------------------

/* Has _advance run soon, for a call made outside of it. */
auto ca::http::impl::connection::_call_soon(void) noexcept -> void {

	if (_advancing || _called)
		return;
	_called = true;
	this->reactor().schedule_at(*this, 0);
}

/* Whether part of a response waits for the peer to make room, in the socket or in what HTTP/2
   lets be sent. */
[[nodiscard]] auto ca::http::impl::connection::_is_stalled(void) noexcept -> bool {

	for (ca::usz i = 0U; i < this->_count(); ++i) {
		const ca::http::exchange& x = this->_at(i);
		if (x._has_tail || x._wants_room || (_engine.h2() != nullptr && _engine.h2()->is_waiting(x._stream)))
			return true;
	}
	return false;
}

/* Sets the interest and the timer by what is waited for. */
auto ca::http::impl::connection::_wait(void) noexcept -> void {

	const bool writes = this->_has_output();
	const ca::u32 interest = (this->_wants_input() ? ca::io::interest::readable : ca::io::interest::none) | (writes ? ca::io::interest::writable : ca::io::interest::none);
	if (!this->reactor().change(*this, interest)) [[unlikely]] {
		this->end(ca::http::exchange_end::aborted);
		return;
	}

	const ca::http::server_options& options = _server->options();
	wait what = wait::nothing;
	ca::i64 delay = 0;
	if (writes || this->_is_stalled()) {
		 what = wait::reader;
		delay = options.write_timeout;
	}
	else if (_tls != nullptr && !_tls->is_established()) {
		 what = wait::head;
		delay = options.head_timeout;
	}
	else {
		switch (_engine.waits_for()) {
		case ca::http::impl::h1_wait::request:
			 what = wait::request;
			delay = options.idle_timeout;
			break;
		case ca::http::impl::h1_wait::head:
			 what = wait::head;
			delay = options.head_timeout;
			break;
		case ca::http::impl::h1_wait::body:
			if (_engine.wants_input()) {
				 what = wait::body;
				delay = options.body_timeout;
			}
			break;
		case ca::http::impl::h1_wait::response:
			break;
		}
	}
	const bool same = what == _waits && (what == wait::head ? _timed == _engine.progress() : !_progressed);
	_progressed = false;
	     _timed = _engine.progress();
	if (!same || !this->is_scheduled())
		this->_wait_until(what, same ? _due : (what == wait::nothing ? NEVER : after(delay)));
}

/* The timer is left where it is when it comes earlier than due: on_timer puts it off then, so a
   busy connection rarely touches the reactor's heap. */
auto ca::http::impl::connection::_wait_until(const wait what, const ca::i64 due) noexcept -> void {

	_waits = what;
	  _due = due;
	if (_due != NEVER && !_called && (!this->is_scheduled() || this->deadline() > _due))
		this->reactor().schedule_at(*this, _due);
}

/* Everything is sent. A socket closed with input unread resets the connection, which may cost
   the peer the end of the response: only the sending side is shut, and the peer is read until it
   closes too. */
auto ca::http::impl::connection::_say_goodbye(void) noexcept -> void {

	if (_engine.input_ended() || !ca::sys::shutdown(_fd, ca::sys::shutdown_side::write) || !this->reactor().change(*this, ca::io::interest::readable)) {
		this->end(ca::http::exchange_end::completed);
		return;
	}
	this->_wait_until(wait::goodbye, after(_server->options().linger_timeout));
}


// -- EXCHANGE ---------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::connection::consume(ca::http::exchange& x, const ca::usz count) noexcept -> ca::result<void> {

	const auto done = _engine.consume(x._stream, count);
	if (done)
		this->_call_soon();
	return done;
}

[[nodiscard]] auto ca::http::impl::connection::respond(ca::http::exchange& x, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::sv::str body) noexcept -> ca::result<void> {

	const auto whole = _engine.respond(x._stream, status, fields, body, _server->date_text());
	if (whole || whole.error() != ca::errc::no_space) {
		if (whole)
			this->_call_soon();
		return whole;
	}
	const auto begun = this->begin(x, status, fields, ca::optional<ca::u64>{body.size()});
	if (!begun) [[unlikely]]
		return begun.propagate();
	const auto sent = this->send(x, body);
	if (!sent) [[unlikely]]
		return sent.propagate();
	const ca::sv::str rest = body.without_prefix(*sent);
	if (rest.empty())
		return this->finish(x);
	const auto block = _server->table()._allocate(*_server, rest.size(), 1U);
	if (!block) [[unlikely]]
		return block.propagate();
	      x._tail = static_cast<char*>(block->data());
	 x._tail_size = rest.size();
	   x._tail_at = 0U;
	  x._has_tail = true;
	x._wants_room = false;
	ca::copy_bytes(x._tail, rest.data(), rest.size());
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::connection::begin(ca::http::exchange& x, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::optional<ca::u64> length) noexcept -> ca::result<void> {

	const auto begun = _engine.begin(x._stream, status, fields, length, _server->date_text());
	if (begun)
		this->_call_soon();
	return begun;
}

[[nodiscard]] auto ca::http::impl::connection::send(ca::http::exchange& x, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	if (x._has_tail) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	const auto sent = _engine.send(x._stream, bytes);
	if (sent) {
		x._wants_room = *sent < bytes.size();
		this->_call_soon();
	}
	return sent;
}

[[nodiscard]] auto ca::http::impl::connection::finish(ca::http::exchange& x) noexcept -> ca::result<void> {

	if (x._has_tail) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	const auto done = _engine.finish(x._stream);
	if (done)
		this->_call_soon();
	return done;
}

auto ca::http::impl::connection::abort(ca::http::exchange& x) noexcept -> void {

	x._aborted = true;
	this->_call_soon();
}
