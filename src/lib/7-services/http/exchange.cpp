#include "7-services/http/exchange.hpp"
#include "7-services/http/impl/connection.hpp"


// -- ACCESSORS --------------------------------------------------------------

[[nodiscard]] auto ca::http::exchange::request(void) const noexcept -> const ca::http::request& {
	return _connection->request(*this);
}

[[nodiscard]] auto ca::http::exchange::method(void) const noexcept -> ca::sv::str {
	return this->request().method();
}

[[nodiscard]] auto ca::http::exchange::path(void) const noexcept -> ca::sv::str {
	return this->request().path();
}

[[nodiscard]] auto ca::http::exchange::query(void) const noexcept -> ca::sv::str {
	return this->request().query();
}

[[nodiscard]] auto ca::http::exchange::authority(void) const noexcept -> ca::sv::str {
	return this->request().authority();
}

[[nodiscard]] auto ca::http::exchange::field(const ca::sv::str name) const noexcept -> ca::optional<ca::sv::str> {
	return this->request().fields().get(name);
}

[[nodiscard]] auto ca::http::exchange::id(void) const noexcept -> ca::http::exchange_id {
	return _connection->id(*this);
}

[[nodiscard]] auto ca::http::exchange::reactor(void) const noexcept -> ca::io::reactor& {
	return _connection->reactor();
}

[[nodiscard]] auto ca::http::exchange::is_secure(void) const noexcept -> bool {
	return _connection->is_secure();
}

[[nodiscard]] auto ca::http::exchange::is_begun(void) const noexcept -> bool {
	return _connection->is_begun(*this);
}

[[nodiscard]] auto ca::http::exchange::is_finished(void) const noexcept -> bool {
	return _connection->is_finished(*this);
}


// -- REQUEST BODY -----------------------------------------------------------

[[nodiscard]] auto ca::http::exchange::consume(const ca::usz count) noexcept -> ca::result<void> {
	return _connection->consume(*this, count);
}


// -- RESPONSE ---------------------------------------------------------------

[[nodiscard]] auto ca::http::exchange::respond(const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::sv::str body) noexcept -> ca::result<void> {
	return _connection->respond(*this, status, fields, body);
}

[[nodiscard]] auto ca::http::exchange::respond(const ca::u32 status, const ca::sv::str body) noexcept -> ca::result<void> {
	return _connection->respond(*this, status, ca::borrowed_slice<const ca::http::field>{}, body);
}

[[nodiscard]] auto ca::http::exchange::begin(const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::optional<ca::u64> length) noexcept -> ca::result<void> {
	return _connection->begin(*this, status, fields, length);
}

[[nodiscard]] auto ca::http::exchange::send(const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {
	return _connection->send(*this, bytes);
}

[[nodiscard]] auto ca::http::exchange::finish(void) noexcept -> ca::result<void> {
	return _connection->finish(*this);
}

auto ca::http::exchange::abort(void) noexcept -> void {
	_connection->abort(*this);
}
