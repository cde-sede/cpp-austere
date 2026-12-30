#include "1-primitives/debug/trap.hpp"
#include "1-primitives/limits.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/memory/placement_new.hpp"
#include "1-primitives/numeric/align_up.hpp"
#include "1-primitives/numeric/max.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/h1_memory.hpp"
#include "5-collections/tls/impl/server_name.hpp"
#include "7-services/http/impl/authority_of.hpp"
#include "7-services/http/impl/client_connection.hpp"
#include "7-services/http/impl/client_core.hpp"
#include "7-services/http/impl/client_tls.hpp"


namespace {

	constexpr ca::i64 NEVER = ca::limits<ca::i64>::max();
	constexpr ca::u32 MAX_CONNECTIONS = 1U << 20U;

	[[noreturn, gnu::cold, gnu::noinline]] auto moved_a_connected_client(void) noexcept -> void {
		ca::trap();
	}

} // namespace


// -- LIFECYCLE --------------------------------------------------------------

ca::http::impl::client_core::client_core(ca::io::reactor& reactor, const ca::http::impl::call_table& table, const ca::http::client_options& options) noexcept
: _reactor{&reactor}, _table{&table}, _slots{nullptr}, _options{options}, _serial{0U}, _connections{0U}, _calls{0U}, _closed{false}, _ending{false} {
}

ca::http::impl::client_core::client_core(self&& other) noexcept
: self{*other._reactor, *other._table, other._options} {

	if (other._connections != 0U || other._calls != 0U) [[unlikely]]
		moved_a_connected_client();
	 _slots = ca::exchange(other._slots, nullptr);
	_serial = other._serial;
	_closed = other._closed;
}

[[nodiscard]] auto ca::http::impl::client_core::open(void) noexcept -> ca::result<void> {

	if (!ca::http::impl::are_usable(_options.limits) || _options.max_connections == 0U || _options.max_connections > MAX_CONNECTIONS) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	const auto block = _table->_allocate(*this, _options.max_connections * sizeof(*_slots), alignof(ca::http::impl::client_connection*));
	if (!block) [[unlikely]]
		return block.propagate();
	_slots = static_cast<ca::http::impl::client_connection**>(block->data());
	for (ca::u32 i = 0U; i < _options.max_connections; ++i)
		ca::construct_at(_slots + i, nullptr);
	return ca::result<void>{};
}

auto ca::http::impl::client_core::drain(void) noexcept -> void {

	_closed = true;
	for (ca::u32 i = 0U; _slots != nullptr && i < _options.max_connections; ++i)
		if (_slots[i] != nullptr && _slots[i]->current() == nullptr)
			this->release(*_slots[i]);
}

[[nodiscard]] auto ca::http::impl::client_core::cleanup(void) noexcept -> ca::result<void> {

	if (_slots == nullptr)
		return ca::result<void>{};
	if (_ending) [[unlikely]]
		return ca::failure{ca::errc::busy};
	for (ca::u32 i = 0U; i < _options.max_connections; ++i)
		if (_slots[i] != nullptr && _slots[i]->is_advancing()) [[unlikely]]
			return ca::failure{ca::errc::busy};
	_closed = true;
	for (ca::u32 i = 0U; i < _options.max_connections; ++i)
		if (_slots[i] != nullptr)
			_slots[i]->end(ca::errc::connection_aborted);
	_table->_deallocate(*this, ca::allocation{_slots, _options.max_connections * sizeof(*_slots)}, alignof(ca::http::impl::client_connection*));
	_slots = nullptr;
	return ca::result<void>{};
}


// -- ACCESSORS --------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::client_core::find(const ca::http::call_id id) const noexcept -> ca::http::call* {

	for (ca::u32 i = 0U; _slots != nullptr && i < _options.max_connections; ++i) {
		ca::http::call* const c = _slots[i] != nullptr ? _slots[i]->current() : nullptr;
		if (c != nullptr && c->_id == id)
			return c;
	}
	return nullptr;
}

[[nodiscard]] auto ca::http::impl::client_core::after(const ca::i64 delay) noexcept -> ca::i64 {

	const ca::i64 at = ca::sys::now(ca::sys::clock::monotonic);
	return delay < 0 || delay > NEVER - at ? NEVER : at + delay;
}


// -- CALLS ------------------------------------------------------------------

/* The size of a call's block, and where its handler starts. */
[[nodiscard]] auto ca::http::impl::client_core::_call_layout(ca::usz& handler, ca::usz& alignment) const noexcept -> ca::usz {

	alignment = ca::max(alignof(ca::http::call), _table->_handler_alignment);
	  handler = sizeof(ca::http::call);
	(void)ca::align_up(handler, _table->_handler_alignment);
	return handler + _table->_handler_size;
}

[[nodiscard]] auto ca::http::impl::client_core::start(const ca::sys::ipv4_endpoint endpoint, const ca::http::outgoing_request& request, const void* const context) noexcept -> ca::result<ca::http::call_id> {

	if (_slots == nullptr || _closed) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	char text[ca::http::impl::ENDPOINT_TEXT];
	const ca::sv::str host = _options.tls.holds() ? ca::http::impl::host_of(request.authority.empty() ? ca::http::impl::authority_of(endpoint, true, text) : request.authority) : ca::sv::str{};
	if (_options.tls.holds() && !ca::tls::impl::is_server_name(host)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	bool made = false;
	const auto connection = this->_connection_to(endpoint, host, made);
	if (!connection)
		return connection.propagate();
	ca::http::impl::client_connection& taken = **connection;

	ca::usz handler = 0U;
	ca::usz alignment = 0U;
	const ca::usz size = this->_call_layout(handler, alignment);
	const auto block = _table->_allocate(*this, size, alignment);
	if (!block) [[unlikely]] {
		if (made)
			this->release(taken);
		return block.propagate();
	}
	char* const memory = static_cast<char*>(block->data());
	ca::http::call* const c = ::new (memory, ca::impl::placement{}) ca::http::call{*this, memory + handler, ca::http::call_id{_serial + 1U}, self::after(_options.total_timeout)};
	ca::result<void> done = made ? taken.open() : ca::result<void>{};
	if (done)
		done = taken.take(*c, request);
	if (!done) [[unlikely]] {
		ca::destroy_at(c);
		_table->_deallocate(*this, *block, alignment);
		if (made || !taken.is_ready())
			this->release(taken);
		return done.propagate();
	}
	_table->_open(memory + handler, context);
	++_serial;
	++_calls;
	return c->_id;
}

auto ca::http::impl::client_core::end_call(ca::http::call& c, const ca::result<void>& done) noexcept -> void {

	const bool outer = ca::exchange(_ending, true);
	_table->_on_close(c._handler, done);
	_ending = outer;
	--_calls;
	ca::usz handler = 0U;
	ca::usz alignment = 0U;
	const ca::usz size = this->_call_layout(handler, alignment);
	ca::destroy_at(&c);
	_table->_deallocate(*this, ca::allocation{&c, size}, alignment);
}


// -- CONNECTIONS ------------------------------------------------------------

/* The size of a connection's block, and where its parts start. */
[[nodiscard]] auto ca::http::impl::client_core::_connection_layout(ca::usz& buffers, ca::usz& tls, ca::usz& alignment) const noexcept -> ca::usz {

	alignment = ca::max(alignof(ca::http::impl::client_connection), alignof(ca::http::field));
	  buffers = sizeof(ca::http::impl::client_connection);
	(void)ca::align_up(buffers, alignof(ca::http::field));
	tls = buffers + ca::http::impl::h1_memory(_options.limits);
	if (!_options.tls.holds())
		return tls;
	alignment = ca::max(alignment, alignof(ca::http::impl::client_tls));
	(void)ca::align_up(tls, alignof(ca::http::impl::client_tls));
	return tls + sizeof(ca::http::impl::client_tls);
}

/* An idle connection to endpoint, and over TLS to host, or a new one, without its socket: in a free slot, or in place of
   the idle one that would go first. errc::busy when every connection carries a call. */
[[nodiscard]] auto ca::http::impl::client_core::_connection_to(const ca::sys::ipv4_endpoint endpoint, const ca::sv::str host, bool& made) noexcept -> ca::result<ca::http::impl::client_connection*> {

	ca::u32 slot = NO_SLOT;
	ca::http::impl::client_connection* oldest = nullptr;
	for (ca::u32 i = 0U; i < _options.max_connections; ++i) {
		ca::http::impl::client_connection* const c = _slots[i];
		if (c == nullptr) {
			slot = slot == NO_SLOT ? i : slot;
			continue;
		}
		if (!c->is_ready())
			continue;
		if (c->endpoint() == endpoint && c->host() == host) {
			if (c->is_fresh())
				return c;
			this->release(*c);
			slot = slot == NO_SLOT ? i : slot;
			continue;
		}
		if (oldest == nullptr || c->due() < oldest->due())
			oldest = c;
	}
	if (slot == NO_SLOT) {
		if (oldest == nullptr)
			return ca::failure{ca::errc::busy};
		slot = oldest->slot();
		this->release(*oldest);
	}

	ca::usz buffers = 0U;
	ca::usz tls = 0U;
	ca::usz alignment = 0U;
	const ca::usz size = this->_connection_layout(buffers, tls, alignment);
	const auto block = _table->_allocate(*this, size, alignment);
	if (!block) [[unlikely]]
		return block.propagate();
	char* const memory = static_cast<char*>(block->data());
	ca::http::impl::client_connection* const c = reinterpret_cast<ca::http::impl::client_connection*>(memory);
	ca::http::impl::client_tls* const secured = _options.tls.holds() ? ::new (memory + tls, ca::impl::placement{}) ca::http::impl::client_tls{_options.tls, host} : nullptr;
	ca::construct_at(c, *this, memory + buffers, secured, endpoint, slot);
	_slots[slot] = c;
	++_connections;
	made = true;
	return c;
}

auto ca::http::impl::client_core::release(ca::http::impl::client_connection& connection) noexcept -> void {

	connection.close();
	_slots[connection.slot()] = nullptr;
	--_connections;
	ca::usz buffers = 0U;
	ca::usz tls = 0U;
	ca::usz alignment = 0U;
	const ca::usz size = this->_connection_layout(buffers, tls, alignment);
	ca::destroy_at(&connection);
	_table->_deallocate(*this, ca::allocation{&connection, size}, alignment);
}
