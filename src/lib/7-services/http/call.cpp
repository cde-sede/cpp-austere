#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "7-services/http/call.hpp"
#include "7-services/http/impl/client_connection.hpp"
#include "7-services/http/impl/client_core.hpp"


namespace {

	constexpr ca::http::response NO_RESPONSE{};

} // namespace


// -- ACCESSORS --------------------------------------------------------------

[[nodiscard]] auto ca::http::call::response(void) const noexcept -> const ca::http::response& {
	return _connection != nullptr ? _connection->response() : NO_RESPONSE;
}

[[nodiscard]] auto ca::http::call::status(void) const noexcept -> ca::u32 {
	return this->response().status();
}

[[nodiscard]] auto ca::http::call::field(const ca::sv::str name) const noexcept -> ca::optional<ca::sv::str> {
	return this->response().fields().get(name);
}

[[nodiscard]] auto ca::http::call::reactor(void) const noexcept -> ca::io::reactor& {
	return _client->reactor();
}


// -- METHODS ----------------------------------------------------------------

[[nodiscard]] auto ca::http::call::send(const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	if (_connection == nullptr) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	return _connection->send(bytes);
}

[[nodiscard]] auto ca::http::call::finish(void) noexcept -> ca::result<void> {

	if (_connection == nullptr) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	return _connection->finish();
}

[[nodiscard]] auto ca::http::call::consume(const ca::usz count) noexcept -> ca::result<void> {

	if (_connection == nullptr) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	return _connection->consume(count);
}

auto ca::http::call::abort(void) noexcept -> void {
	if (_connection != nullptr)
		_connection->abort(ca::errc::connection_aborted);
}
