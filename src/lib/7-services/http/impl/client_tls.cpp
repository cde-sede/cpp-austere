#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/memory/launder.hpp"
#include "5-collections/tls/impl/client_handshake.hpp"
#include "7-services/http/impl/client_tls.hpp"


namespace {

	constexpr ca::sv::str PROTOCOLS[] = {"http/1.1"};

} // namespace


ca::http::impl::client_tls::client_tls(const ca::tls::trust& trust, const ca::sv::str host) noexcept
: _trust{trust}, _host_size{host.size()}, _open{false} {
	ca::copy_bytes(_host, host.data(), host.size());
}

[[nodiscard]] auto ca::http::impl::client_tls::engine(void) noexcept -> engine_type& {
	return *ca::launder(reinterpret_cast<engine_type*>(_engine));
}

[[nodiscard]] auto ca::http::impl::client_tls::engine(void) const noexcept -> const engine_type& {
	return *ca::launder(reinterpret_cast<const engine_type*>(_engine));
}

[[nodiscard]] auto ca::http::impl::client_tls::open(void) noexcept -> ca::result<void> {

	ca::construct_at(reinterpret_cast<engine_type*>(_engine), static_cast<void*>(_memory), ca::tls::impl::client_handshake{_trust, this->host(), PROTOCOLS});
	_open = true;
	return this->engine().start();
}

auto ca::http::impl::client_tls::close(void) noexcept -> void {

	this->engine().cleanup();
	ca::destroy_at(&this->engine());
	_open = false;
}
