#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/optional.hpp"
#include "5-collections/http/impl/head_writer.hpp"
#include "7-services/http/impl/authority_of.hpp"


[[nodiscard]] auto ca::http::impl::authority_of(const ca::sys::ipv4_endpoint endpoint, const bool secure, char (&to)[ca::http::impl::ENDPOINT_TEXT]) noexcept -> ca::sv::str {

	ca::http::impl::head_writer out{to, to + ENDPOINT_TEXT, true};
	for (ca::u32 i = 0U; i < 4U; ++i) {
		if (i != 0U)
			out.put(".");
		out.put_number(endpoint.octet(i));
	}
	if (endpoint.port() != (secure ? 443U : 80U)) {
		out.put(":");
		out.put_number(endpoint.port());
	}
	return ca::sv::str{to, static_cast<ca::usz>(out._at - to)};
}

[[nodiscard]] auto ca::http::impl::host_of(const ca::sv::str authority) noexcept -> ca::sv::str {

	if (authority.starts_with("["))
		return authority.prefix(authority.find("]").value_or(0U)).without_prefix(1U);
	return authority.prefix(authority.find(":").value_or(authority.size()));
}
