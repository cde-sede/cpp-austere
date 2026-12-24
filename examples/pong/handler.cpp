// Model B: one object per request, on a reactor the program owns. GET /ping answers pong, numbered
// by a count the requests share, on port 8081.
#include "ca/format.hpp"
#include "ca/http.hpp"
#include "ca/net.hpp"
#include "ca/reactor.hpp"
#include "ca/server.hpp"
#include "ca/str.hpp"

struct table final {
	ca::u64 pongs{0U};
};

struct pong final {

	using context_type = table*;

	table* shared;

	explicit pong(table* const t) noexcept
	: shared{t} {
	}

	auto on_request(ca::http::exchange& x) noexcept -> ca::result<void> {

		if (x.path() != "/ping")
			return ca::http::refuse(404U);
		auto text = ca::format("pong {}\n", ++shared->pongs);
		if (!text)
			return text.propagate();
		const auto answered = x.respond(200U, {{"content-type", "text/plain"}}, *text);
		const auto cleaned = text->cleanup();
		return answered ? cleaned : answered;
	}
};

auto main(void) -> int {

	auto reactor = ca::io::reactor::make();
	if (!reactor)
		return 1;
	table shared{};
	auto server = ca::http::server<pong>::make(*reactor, ca::sys::ipv4_endpoint::loopback(8081U), &shared);
	if (!server || !server->start())
		return 2;
	const auto ran = reactor->run();
	return server->cleanup() && reactor->cleanup() && ran ? 0 : 3;
}
