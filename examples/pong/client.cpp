// The other side: asks a pong server (any of the cleartext ones here) for /ping, on port 8080.
#include "ca/fetch.hpp"
#include "ca/print.hpp"

auto main(void) -> int {

	auto reply = ca::http::fetch(ca::sys::ipv4_endpoint::loopback(8080U), {.target = "/ping"});
	if (!reply) {
		(void)ca::print("no answer: {}\n", reply.error());
		return 1;
	}
	(void)ca::print("{} {}", reply->status(), reply->body());
	const bool pong = reply->status() == 200U;
	return reply->cleanup() && pong ? 0 : 1;
}
