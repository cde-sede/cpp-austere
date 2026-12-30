#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/numeric/align_up.hpp"
#include "1-primitives/numeric/max.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/debug/trap.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/net/accept.hpp"
#include "3-system/net/bind.hpp"
#include "3-system/net/listen.hpp"
#include "3-system/net/local_endpoint.hpp"
#include "3-system/net/set_socket_option.hpp"
#include "3-system/net/socket_option.hpp"
#include "3-system/net/tcp_socket.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "5-collections/http/impl/h1_memory.hpp"
#include "5-collections/tls/impl/engine_core.hpp"
#include "6-resources/io/interest.hpp"
#include "7-services/http/impl/connection.hpp"
#include "7-services/http/impl/server_core.hpp"


namespace {

	constexpr int SOCKET_FLAGS = ca::fs::cloexec_t::OPEN_VALUE | ca::fs::nonblock_t::OPEN_VALUE;
	constexpr ca::u32 ACCEPTS_PER_ROUND = 64U;
	constexpr ca::i64 PAUSE = 100000000;
	constexpr ca::i64 SECOND = 1000000000;
	constexpr ca::sv::str PROTOCOLS[] = {"h2", "http/1.1"};

	[[noreturn, gnu::cold, gnu::noinline]] auto moved_a_started_server(void) noexcept -> void {
		ca::trap();
	}

	[[nodiscard]] auto listen_on(const int fd, const ca::sys::ipv4_endpoint endpoint, const bool reuse_port) noexcept -> ca::result<void> {

		ca::result<void> done = ca::sys::set_socket_option(fd, ca::sys::socket_option::reuse_address, true);
		if (done && reuse_port)
			done = ca::sys::set_socket_option(fd, ca::sys::socket_option::reuse_port, true);
		if (done)
			done = ca::sys::bind(fd, endpoint);
		if (done)
			done = ca::sys::listen(fd, -1);
		return done;
	}

} // namespace


// -- LIFECYCLE --------------------------------------------------------------

ca::http::impl::server_core::server_core(ca::io::reactor& reactor, const ca::http::impl::service_table& table, const ca::http::server_options& options) noexcept
: _reactor{&reactor}, _table{&table}, _slots{nullptr}, _options{options}, _date{}, _date_seconds{0}, _listener{-1}, _free_slot{NO_SLOT}, _connections{0U} {
}

ca::http::impl::server_core::server_core(self&& other) noexcept
: self{*other._reactor, *other._table, other._options} {

	if (other.is_watched() || other._connections != 0U) [[unlikely]]
		moved_a_started_server();
	    _slots = ca::exchange(other._slots, nullptr);
	 _listener = ca::exchange(other._listener, -1);
	_free_slot = ca::exchange(other._free_slot, NO_SLOT);
}

[[nodiscard]] auto ca::http::impl::server_core::open(const ca::sys::ipv4_endpoint endpoint) noexcept -> ca::result<void> {

	if (!ca::http::impl::are_usable(_options.limits) || _options.max_connections == 0U || _options.max_connections == NO_SLOT) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	const auto made = ca::sys::tcp_socket(SOCKET_FLAGS);
	if (!made) [[unlikely]]
		return made.propagate();
	const auto listening = listen_on(*made, endpoint, _options.reuse_port);
	if (!listening) [[unlikely]] {
		(void)ca::sys::close(*made);
		return listening.propagate();
	}
	const auto block = _table->_allocate(*this, _options.max_connections * sizeof(ca::http::impl::connection_slot), alignof(ca::http::impl::connection_slot));
	if (!block) [[unlikely]] {
		(void)ca::sys::close(*made);
		return block.propagate();
	}
	 _listener = *made;
	    _slots = static_cast<ca::http::impl::connection_slot*>(block->data());
	_free_slot = 0U;
	for (ca::u32 i = 0U; i < _options.max_connections; ++i)
		ca::construct_at(_slots + i, ca::http::impl::connection_slot{nullptr, 1U, i + 1U == _options.max_connections ? NO_SLOT : i + 1U});
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::server_core::start(void) noexcept -> ca::result<void> {
	return _reactor->watch(*this, _listener, ca::io::interest::readable);
}

[[nodiscard]] auto ca::http::impl::server_core::drain(void) noexcept -> ca::result<void> {

	(void)_reactor->cancel(*this);
	const ca::result<void> stopped = this->is_watched() ? _reactor->unwatch(*this) : ca::result<void>{};
	for (ca::u32 i = 0U; _slots != nullptr && i < _options.max_connections; ++i)
		if (_slots[i]._connection != nullptr)
			_slots[i]._connection->close_after();
	return stopped;
}

[[nodiscard]] auto ca::http::impl::server_core::cleanup(void) noexcept -> ca::result<void> {

	if (_slots == nullptr)
		return ca::result<void>{};
	for (ca::u32 i = 0U; i < _options.max_connections; ++i)
		if (_slots[i]._connection != nullptr && _slots[i]._connection->is_advancing()) [[unlikely]]
			return ca::failure{ca::errc::busy};
	(void)_reactor->cancel(*this);
	const ca::result<void> stopped = this->is_watched() ? _reactor->unwatch(*this) : ca::result<void>{};
	for (ca::u32 i = 0U; i < _options.max_connections; ++i)
		if (_slots[i]._connection != nullptr)
			_slots[i]._connection->end(ca::http::exchange_end::stopped);
	_table->_deallocate(*this, ca::allocation{_slots, _options.max_connections * sizeof(ca::http::impl::connection_slot)}, alignof(ca::http::impl::connection_slot));
	    _slots = nullptr;
	_free_slot = NO_SLOT;
	const auto closed = ca::sys::close(ca::exchange(_listener, -1));
	return stopped ? closed : stopped;
}


// -- ACCESSORS --------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::server_core::endpoint(void) const noexcept -> ca::result<ca::sys::ipv4_endpoint> {
	return ca::sys::local_endpoint(_listener);
}

[[nodiscard]] auto ca::http::impl::server_core::date_text(void) noexcept -> ca::sv::str {

	const ca::i64 seconds = ca::sys::now(ca::sys::clock::realtime) / SECOND;
	if (seconds != _date_seconds) [[unlikely]] {
		        _date = ca::http::date{seconds};
		_date_seconds = seconds;
	}
	return _date.view();
}

[[nodiscard]] auto ca::http::impl::server_core::find(const ca::http::exchange_id id) const noexcept -> ca::http::exchange* {

	if (_slots == nullptr || id.slot() >= _options.max_connections)
		return nullptr;
	const ca::http::impl::connection_slot& slot = _slots[id.slot()];
	if (slot._connection == nullptr || slot._serial != id.serial())
		return nullptr;
	return slot._connection->exchange_of(id.stream());
}


// -- CONNECTIONS ------------------------------------------------------------

/* The size of a connection's block, and where its parts start. */
[[nodiscard]] auto ca::http::impl::server_core::_layout(ca::usz& handler, ca::usz& buffers, ca::usz& tls, ca::usz& alignment) const noexcept -> ca::usz {

	alignment = ca::max(ca::max(alignof(ca::http::impl::connection), alignof(ca::http::field)), _table->_handler_alignment);
	  handler = sizeof(ca::http::impl::connection);
	(void)ca::align_up(handler, _table->_handler_alignment);
	buffers = handler + _table->_handler_size;
	(void)ca::align_up(buffers, alignof(ca::http::field));
	tls = buffers + ca::http::impl::h1_memory(_options.limits);
	if (!_options.tls.holds())
		return tls;
	alignment = ca::max(alignment, alignof(ca::tls::impl::engine_core));
	(void)ca::align_up(tls, alignof(ca::tls::impl::engine_core));
	return tls + sizeof(ca::tls::impl::engine_core) + ca::tls::impl::engine_core::MEMORY;
}

auto ca::http::impl::server_core::on_readable(ca::io::reactor&) noexcept -> void {
	for (ca::u32 taken = 0U; taken < ACCEPTS_PER_ROUND; ++taken) {
		if (_free_slot == NO_SLOT) {
			this->_pause();
			return;
		}
		const auto fd = ca::sys::accept(_listener, SOCKET_FLAGS);
		if (!fd) {
			if (fd.error() == ca::errc::connection_aborted)
				continue;
			if (fd.error() != ca::errc::try_again)
				this->_pause();
			return;
		}
		if (!this->_welcome(*fd)) {
			(void)ca::sys::close(*fd);
			this->_pause();
			return;
		}
	}
}

/* Makes the connection of a socket; false when it cannot, the socket still the caller's. */
[[nodiscard]] auto ca::http::impl::server_core::_welcome(const int fd) noexcept -> bool {

	(void)ca::sys::set_socket_option(fd, ca::sys::socket_option::no_delay, true);
	ca::usz handler = 0U;
	ca::usz buffers = 0U;
	ca::usz tls = 0U;
	ca::usz alignment = 0U;
	const ca::usz size = this->_layout(handler, buffers, tls, alignment);
	const auto block = _table->_allocate(*this, size, alignment);
	if (!block) [[unlikely]]
		return false;
	char* const memory = static_cast<char*>(block->data());
	ca::http::impl::connection_slot& slot = _slots[_free_slot];
	ca::http::impl::connection* const made = reinterpret_cast<ca::http::impl::connection*>(memory);
	ca::tls::impl::engine_core* secured = nullptr;
	if (_options.tls.holds()) {
		secured = reinterpret_cast<ca::tls::impl::engine_core*>(memory + tls);
		ca::construct_at(secured, memory + tls + sizeof(ca::tls::impl::engine_core), ca::tls::impl::server_handshake{_options.tls, _options.http2 ? ca::borrowed_slice<const ca::sv::str>{PROTOCOLS} : ca::borrowed_slice<const ca::sv::str>{PROTOCOLS}.without_prefix(1U)});
	}
	ca::construct_at(made, *this, memory + handler, memory + buffers, secured, fd, _free_slot, slot._serial);
	if (!made->start()) [[unlikely]] {
		_table->_deallocate(*this, ca::allocation{memory, size}, alignment);
		return false;
	}
	      _free_slot = slot._next_free;
	slot._connection = made;
	++_connections;
	return true;
}

auto ca::http::impl::server_core::release(ca::http::impl::connection& connection) noexcept -> void {

	const ca::u32 index = connection.slot();
	ca::http::impl::connection_slot& slot = _slots[index];
	slot._connection = nullptr;
	 slot._next_free = _free_slot;
	++slot._serial;
	_free_slot = index;
	--_connections;
	ca::usz handler = 0U;
	ca::usz buffers = 0U;
	ca::usz tls = 0U;
	ca::usz alignment = 0U;
	const ca::usz size = this->_layout(handler, buffers, tls, alignment);
	ca::destroy_at(&connection);
	_table->_deallocate(*this, ca::allocation{&connection, size}, alignment);
	if (this->is_watched() && this->interest() == ca::io::interest::none && !this->is_scheduled())
		_reactor->schedule_at(*this, 0);
}


// -- PAUSING ----------------------------------------------------------------

/* Stops accepting: until a connection ends when every slot is taken, for a moment otherwise. */
auto ca::http::impl::server_core::_pause(void) noexcept -> void {

	(void)_reactor->change(*this, ca::io::interest::none);
	if (_free_slot != NO_SLOT)
		_reactor->schedule_after(*this, PAUSE);
}

auto ca::http::impl::server_core::on_timer(ca::io::reactor&) noexcept -> void {
	if (this->is_watched() && !_reactor->change(*this, ca::io::interest::readable)) [[unlikely]]
		_reactor->schedule_after(*this, PAUSE);
}
