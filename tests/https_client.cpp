// expect: exit 0
// link: both
// ca::http::client over TLS, client and server on one thread: against ca::http::server, small and
// large bodies both ways, connections kept, for the same host only; servers that are not who they
// should be; and against a server on a bare engine: bodies that end with the connection, told or cut,
// one that never answers, one in the clear, one that closes a kept connection.
#include "1-primitives/integers/i64.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/read.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/net/accept.hpp"
#include "3-system/net/local_endpoint.hpp"
#include "3-system/net/send.hpp"
#include "3-system/net/tcp_listen.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"
#include "5-collections/string/str.hpp"
#include "5-collections/tls/alert_of.hpp"
#include "5-collections/tls/credentials.hpp"
#include "5-collections/tls/roots.hpp"
#include "5-collections/tls/server_engine.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/tls/openssl.hpp"
#include "7-services/http/buffered_call.hpp"
#include "7-services/http/client.hpp"
#include "7-services/http/fetch.hpp"
#include "7-services/http/make_simple.hpp"
#include "tls/authority.hpp"

namespace {

	constexpr ca::i64 MILLISECOND = 1000000;
	constexpr ca::i64 PATIENCE = 5000 * MILLISECOND;
	constexpr ca::usz LARGE = 700000U;
	constexpr int FLAGS = ca::fs::cloexec_t::OPEN_VALUE | ca::fs::nonblock_t::OPEN_VALUE;

	template <typename F>
	auto until(ca::io::reactor& r, F&& reached) noexcept -> bool {
		const ca::i64 deadline = ca::sys::now(ca::sys::clock::monotonic) + PATIENCE;
		while (!reached())
			if (!r.run_once(MILLISECOND) || ca::sys::now(ca::sys::clock::monotonic) > deadline)
				return false;
		return true;
	}

	/* The outcome of the last call. */
	struct saw final {
			int count{0};
			ca::u32 status{0U};
			ca::error why{};
			ca::str body{};

			auto operator()(ca::result<ca::http::reply<>>& outcome) noexcept -> void {
				++count;
				status = outcome ? outcome->status() : 0U;
				   why = outcome ? ca::error{} : outcome.error();
				body.clear();
				if (outcome)
					(void)body.append(outcome->body());
			}
	};

	using client_type = ca::http::client<ca::http::buffered_call<saw>>;

	/* One call from start to end; false when there is none, or it lasts. */
	auto ask(ca::io::reactor& r, client_type& client, saw& seen, const ca::sys::ipv4_endpoint endpoint, const ca::http::outgoing_request& request) noexcept -> bool {
		const int before = seen.count;
		return client.start(endpoint, request, {&seen}) && until(r, [&]() noexcept -> bool { return seen.count != before; });
	}

	auto refused_with(const saw& seen, const ca::tls::alert expected) noexcept -> bool {
		const auto alert = ca::tls::alert_of(seen.why);
		return seen.status == 0U && alert && *alert == expected;
	}

	auto served(ca::io::reactor& r, const ca::tls::identity& identity, const ca::tls::trust& trust) noexcept -> int {
		auto answer = [](ca::http::exchange& x, const ca::sv::str body) noexcept -> ca::result<void> {
			static const char zeros[LARGE] = {};
			if (!x.is_secure())
				return ca::http::refuse(500U);
			if (x.path() == "/large")
				return x.respond(200U, ca::sv::str{zeros, sizeof(zeros)});
			return x.respond(200U, x.path() == "/host" ? x.authority() : body);
		};
		auto server = ca::http::make_simple(r, ca::sys::ipv4_endpoint::loopback(0U), answer, {.tls = identity});
		auto client = client_type::make(r, {.tls = trust, .max_connections = 4U});
		if (!server || !server->start() || !client)
			return 10;
		const auto endpoint = server->endpoint();
		if (!endpoint)
			return 11;
		saw seen{};
		for (int i = 0; i < 3; ++i)
			if (!ask(r, *client, seen, *endpoint, {.method = "POST", .authority = "localhost", .body = "hello"}) || seen.body != "hello" || server->connections() != 1U)
				return 12;
		if (!ask(r, *client, seen, *endpoint, {.target = "/host"}) || !seen.body.starts_with("127.0.0.1:") || client->connections() != 2U)
			return 13;
		if (!ask(r, *client, seen, *endpoint, {.target = "/host", .authority = "a.wild.test:444"}) || seen.body != "a.wild.test:444" || client->connections() != 3U)
			return 14;
		if (!ask(r, *client, seen, *endpoint, {.target = "/host", .authority = "localhost:9"}) || seen.body != "localhost:9" || client->connections() != 3U)
			return 15;
		if (!ask(r, *client, seen, *endpoint, {.authority = "example.org"}) || !refused_with(seen, ca::tls::alert::bad_certificate) || client->connections() != 3U)
			return 16;
		if (client->start(*endpoint, {.authority = "local host"}, {&seen}) || client->start(*endpoint, {.authority = "[::1"}, {&seen}) || client->start(*endpoint, {.authority = ":443"}, {&seen}) || client->calls() != 0U)
			return 17;

		static char large[LARGE];
		for (ca::usz i = 0U; i < LARGE; ++i)
			large[i] = static_cast<char>(i % 251U);
		if (!ask(r, *client, seen, *endpoint, {.method = "POST", .authority = "localhost", .body = ca::sv::str{large, LARGE}}) || seen.body != ca::sv::str{large, LARGE})
			return 18;
		if (!ask(r, *client, seen, *endpoint, {.target = "/large", .authority = "localhost"}) || seen.body.size() != LARGE || client->connections() != 3U)
			return 19;
		client->drain();
		if (!until(r, [&]() noexcept -> bool { return server->connections() == 0U; }))
			return 20;
		return client->cleanup() && server->cleanup() && seen.body.cleanup() ? 0 : 21;
	}

	/* A server on a bare engine, that answers each request it is told to with answer. */
	struct peer final {
			ca::tls::identity identity;
			int listener;
			int fd{-1};
			int accepted{0};
			ca::optional<ca::tls::server_engine<>> engine{};
			ca::str said{};

			auto drop(void) noexcept -> void {
				if (engine)
					(void)engine->cleanup();
				engine.reset();
				if (fd != -1)
					(void)ca::sys::close(fd);
				fd = -1;
				said.clear();
			}

			/* Moves bytes; true once a whole request came. */
			auto turn(void) noexcept -> bool {
				if (fd == -1) {
					fd = ca::sys::accept(listener, FLAGS).value_or(-1);
					if (fd == -1)
						return false;
					++accepted;
					auto made = ca::tls::server_engine<>::make(identity);
					if (made)
						engine.emplace(ca::move(*made));
				}
				if (!engine)
					return false;
				const auto got = ca::sys::read(fd, engine->input_window());
				if (got)
					engine->received(*got);
				if (!engine->advance())
					return false;
				const ca::span<const ca::byte> text = engine->plaintext();
				(void)said.append(ca::sv::str{reinterpret_cast<const char*>(text.data()), text.size()});
				engine->consume(text.size());
				this->flush();
				return said.view().ends_with("\r\n\r\n");
			}

			auto flush(void) noexcept -> void {
				if (!engine)
					return;
				const auto sent = ca::sys::send(fd, engine->output());
				engine->sent(sent.value_or(0U));
			}

			auto answer(const ca::sv::str text) noexcept -> void {
				if (engine)
					(void)engine->send(text);
				this->flush();
				said.clear();
			}

			/* Says it is done, then leaves. */
			auto part(void) noexcept -> void {
				if (engine)
					engine->close();
				this->flush();
				this->drop();
			}
	};

	auto scripted(ca::io::reactor& r, const ca::tls::identity& identity, const ca::tls::trust& trust) noexcept -> int {
		const auto listener = ca::sys::tcp_listen(ca::sys::ipv4_endpoint::loopback(0U), 8, FLAGS);
		if (!listener)
			return 30;
		const auto endpoint = ca::sys::local_endpoint(*listener);
		auto client = client_type::make(r, {.tls = trust, .connect_timeout = 100 * MILLISECOND});
		if (!endpoint || !client)
			return 31;
		peer p{.identity = identity, .listener = *listener};
		saw seen{};
		const auto start = [&](void) noexcept -> bool {
			seen.count = 0;
			return client->start(*endpoint, {.authority = "localhost"}, {&seen}).ok();
		};
		const auto asked = [&](void) noexcept -> bool { return p.turn(); };
		const auto ended = [&](void) noexcept -> bool { return seen.count == 1; };

		if (!start() || !until(r, asked))
			return 32;
		p.answer("HTTP/1.1 200 OK\r\n\r\nall of it");
		p.part();
		if (!until(r, ended) || seen.status != 200U || seen.body != "all of it")
			return 33;

		if (!start() || !until(r, asked))
			return 34;
		p.answer("HTTP/1.1 200 OK\r\n\r\nhalf of");
		p.drop();
		if (!until(r, ended) || seen.status != 0U || seen.why != ca::errc::connection_reset)
			return 35;

		if (!start() || !until(r, asked))
			return 36;
		p.answer("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\none");
		if (!until(r, ended) || seen.body != "one" || client->connections() != 1U)
			return 37;
		p.part();
		const int before = p.accepted;
		if (!start() || !until(r, asked) || p.accepted != before + 1)
			return 38;
		p.answer("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\ntwo");
		if (!until(r, ended) || seen.body != "two")
			return 39;

		if (!start() || !until(r, asked) || p.accepted != before + 1)
			return 40;
		p.drop();
		if (!until(r, asked) || p.accepted != before + 2)
			return 41;
		p.answer("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nagain");
		if (!until(r, ended) || seen.body != "again")
			return 42;
		p.answer("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nextra");
		if (!until(r, [&]() noexcept -> bool { return client->connections() == 0U; }))
			return 43;
		p.drop();

		if (!start() || !until(r, ended) || seen.why != ca::errc::timed_out)
			return 44;
		(void)ca::sys::close(ca::sys::accept(*listener, FLAGS).value_or(-1));
		if (!start())
			return 45;
		int clear = -1;
		if (!until(r, [&]() noexcept -> bool { clear = ca::sys::accept(*listener, FLAGS).value_or(-1); return clear != -1; }) || !ca::sys::send(clear, ca::sv::str{"HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n"}))
			return 46;
		if (!until(r, ended) || !refused_with(seen, ca::tls::alert::unexpected_message) || !ca::sys::close(clear))
			return 47;
		return client->cleanup() && p.said.cleanup() && seen.body.cleanup() && ca::sys::close(*listener) ? 0 : 48;
	}

} // namespace

auto main(void) -> int {
	auto openssl = ca::tls::openssl::make();
	if (!openssl)
		return openssl.error().cleanup() ? 1 : 2;
	auto credentials = ca::tls::credentials<>::make(openssl->crypto(), tls_test::CHAIN, tls_test::CHAIN_KEY);
	auto roots = ca::tls::roots<>::make(openssl->crypto(), tls_test::ROOT);
	auto reactor = ca::io::reactor::make();
	if (!credentials || !roots || !reactor)
		return 3;
	int failed = served(*reactor, credentials->identity(), roots->trust());
	if (failed == 0)
		failed = scripted(*reactor, credentials->identity(), roots->trust());
	return roots->cleanup() && credentials->cleanup() && reactor->cleanup() && openssl->cleanup() ? failed : 4;
}
