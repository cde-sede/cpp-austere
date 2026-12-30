#include "5-collections/tls/impl/server_name.hpp"


[[nodiscard]] auto ca::tls::impl::is_server_name(const ca::sv::str name) noexcept -> bool {

	if (name.empty() || name.size() > MAX_NAME || name.ends_with("."))
		return false;
	for (const char c : name) {
		const bool alphanumeric = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
		if (!alphanumeric && c != '-' && c != '.' && c != '_' && c != ':')
			return false;
	}
	return true;
}

[[nodiscard]] auto ca::tls::impl::is_address(const ca::sv::str name) noexcept -> bool {

	bool numeric = true;
	for (const char c : name) {
		if (c == ':')
			return true;
		numeric = c == '.' ? true : numeric && c >= '0' && c <= '9';
	}
	return numeric;
}
