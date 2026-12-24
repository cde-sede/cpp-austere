// Model D: the protocol engine alone, the program doing its own I/O: blocking sockets here, one
// connection at a time and one request on each. GET /ping answers pong, on port 8082.
#include "ca/file.hpp"
#include "ca/h1_engine.hpp"
#include "ca/http.hpp"
#include "ca/net.hpp"
#include "ca/sv.hpp"

[[nodiscard]] static auto answer(ca::http::h1_engine<>& engine) noexcept -> ca::result<void> {

	for (;;) {
		auto event = engine.next_event();
		if (!event)
			continue;
		if (!*event)
			return {};
		const ca::http::event& e = **event;
		ca::result<void> done{};
		switch (e.kind()) {
		case ca::http::event_kind::request:
			engine.close_after();
			break;
		case ca::http::event_kind::body:
			done = engine.consume(e.stream(), e.body().size());
			break;
		case ca::http::event_kind::end:
			done = e.request().path() == "/ping"
				? engine.respond(e.stream(), 200U, {{"content-type", "text/plain"}}, "pong\n")
				: engine.respond(e.stream(), 404U, {}, "");
			break;
		case ca::http::event_kind::cancelled:
		case ca::http::event_kind::refused:
			break;
		}
		if (!done)
			return done;
	}
}

[[nodiscard]] static auto talk(const int fd, ca::http::h1_engine<>& engine) noexcept -> ca::result<void> {

	for (;;) {
		const auto answered = answer(engine);
		if (!answered)
			return answered.propagate();
		while (!engine.output().empty()) {
			const auto sent = ca::sys::send(fd, engine.output().bytes());
			if (!sent)
				return sent.propagate();
			engine.sent(*sent);
		}
		if (engine.is_finished())
			return {};
		const auto got = ca::sys::read(fd, engine.input_window());
		if (!got)
			return got.propagate();
		engine.received(*got);
		if (*got == 0U)
			engine.receive_end();
	}
}

auto main(void) -> int {

	const auto listener = ca::sys::tcp_listen(ca::sys::ipv4_endpoint::loopback(8082U), -1, 0);
	if (!listener)
		return 1;
	for (;;) {
		const auto fd = ca::sys::accept(*listener, 0);
		if (!fd)
			return 2;
		auto engine = ca::http::h1_engine<>::make();
		if (!engine)
			return 3;
		static_cast<void>(talk(*fd, *engine));
		if (!engine->cleanup() || !ca::sys::close(*fd))
			return 4;
	}
}
