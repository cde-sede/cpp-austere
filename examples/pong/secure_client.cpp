// The other side of secure.cpp: asks https://localhost:8443 for /ping. Takes the path of the
// certificate to trust, the one given to the server when it signed it itself.
#include "ca/alert_of.hpp"
#include "ca/fetch.hpp"
#include "ca/file.hpp"
#include "ca/openssl.hpp"
#include "ca/print.hpp"
#include "ca/roots.hpp"

auto main(const int count, const char* const* const arguments) -> int {

	if (count != 2)
		return 1;
	char pem[16384];
	const auto fd = ca::sys::open(arguments[1], 0, 0);
	if (!fd)
		return 2;
	const auto size = ca::sys::read(*fd, ca::span<char>{pem});
	if (!ca::sys::close(*fd) || !size)
		return 2;

	auto openssl = ca::tls::openssl::make();
	if (!openssl)
		return 3;
	auto roots = ca::tls::roots<>::make(openssl->crypto(), ca::sv::str{pem, *size});
	if (!roots)
		return 4;
	auto reply = ca::http::fetch(ca::sys::ipv4_endpoint::loopback(8443U), {.target = "/ping", .authority = "localhost:8443"}, {.limits = {.max_body = 1024U}, .tls = roots->trust()});
	if (!reply) {
		const auto alert = ca::tls::alert_of(reply.error());
		if (alert)
			(void)ca::print("no answer: TLS alert {}\n", static_cast<int>(*alert));
		else
			(void)ca::print("no answer: {}\n", reply.error());
		return 5;
	}
	(void)ca::print("{} {}", reply->status(), reply->body());
	const bool pong = reply->status() == 200U;
	return reply->cleanup() && roots->cleanup() && openssl->cleanup() && pong ? 0 : 6;
}
