// Model A: one function per request. GET /ping answers pong, on port 8080.
#include "ca/serve.hpp"

auto main(void) -> int {

	const auto done = ca::http::serve(ca::sys::ipv4_endpoint::loopback(8080U), [](ca::http::exchange& x) noexcept -> ca::result<void> {
		if (x.path() != "/ping")
			return ca::http::refuse(404U);
		return x.respond(200U, {{"content-type", "text/plain"}}, "pong\n");
	});
	return done ? 0 : 1;
}
