// expect: exit 0
// link: both
// ca::http::server over TLS, clients and server on one thread: requests in turn on a connection,
// a body larger than every buffer both ways, a peer that closes, one that speaks no TLS, one that
// breaks a record, one that never finishes its handshake, one that agrees on HTTP/2.
#include "3-system/file/close.hpp"
#include "3-system/file/read.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/net/send.hpp"
#include "3-system/net/tcp_connect.hpp"
#include "5-collections/tls/credentials.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/tls/openssl.hpp"
#include "7-services/http/make_simple.hpp"
#include "http/h2_peer.hpp"
#include "tls/client.hpp"

namespace {

	constexpr ca::usz LARGE = 700000U;
	ca::byte incoming[LARGE + 100000U];
	ca::usz held = 0U;
	bool ended = false;

	struct peer final {
			ca::io::reactor& reactor;
			int fd;

			/* Lets the server run, then reads what it sent. */
			auto turn(void) noexcept -> bool {
				if (!reactor.run_once(1000000))
					return false;
				for (;;) {
					const auto got = ca::sys::read(fd, ca::span<ca::byte>{incoming + held, sizeof(incoming) - held});
					if (!got)
						return got.error() == ca::errc::try_again || got.error() == ca::errc::connection_reset;
					ended = *got == 0U;
					if (ended)
						return true;
					held += *got;
				}
			}

			auto say(ca::span<const ca::byte> bytes) noexcept -> bool {
				for (int i = 0; i < 10000 && !bytes.empty(); ++i) {
					const auto sent = ca::sys::send(fd, bytes);
					if (!sent && sent.error() != ca::errc::try_again)
						return false;
					bytes = bytes.without_prefix(sent.value_or(0U));
					if (!this->turn())
						return false;
				}
				return bytes.empty();
			}
	};

	/* The whole records among what was read. */
	auto whole(void) noexcept -> ca::usz {
		ca::usz at = 0U;
		while (held - at >= 5U) {
			const ca::usz size = 5U + (static_cast<ca::usz>(incoming[at + 3U]) << 8U | incoming[at + 4U]);
			if (held - at < size)
				break;
			at += size;
		}
		return at;
	}

	/* Hands the client whole records; the plaintext size, or -1 for a wrong one. */
	auto take(tls_test::client& client) noexcept -> bool {
		const ca::usz size = whole();
		const bool taken = client.take(ca::span<const ca::byte>{incoming, size});
		for (ca::usz i = size; i < held; ++i)
			incoming[i - size] = incoming[i];
		held -= size;
		return taken;
	}

	auto open(ca::io::reactor& reactor, const ca::sys::ipv4_endpoint endpoint) noexcept -> peer {
		held = 0U;
		ended = false;
		const auto fd = ca::sys::tcp_connect(endpoint, ca::fs::nonblock_t::OPEN_VALUE);
		peer made{reactor, fd.value_or(-1)};
		for (int i = 0; i < 3; ++i)
			(void)made.turn();
		return made;
	}

	auto shake(peer& p, tls_test::client& client, const ca::sv::str protocol = "http/1.1") noexcept -> bool {
		if (!p.say(client.hello({.protocol = protocol})))
			return false;
		for (int i = 0; i < 1000 && !client._flown; ++i)
			if (!p.turn() || !take(client))
				return false;
		return client._flown && p.say(client.finished());
	}

	auto ends(peer& p) noexcept -> bool {
		for (int i = 0; i < 1000 && !ended; ++i)
			if (!p.turn())
				return true;
		return ended;
	}

} // namespace

auto main(void) -> int {
	auto openssl = ca::tls::openssl::make();
	if (!openssl)
		return openssl.error().cleanup() ? 1 : 2;
	tls_test::shared_crypto shared{openssl->crypto()};
	auto credentials = ca::tls::credentials<>::make(shared.crypto(), tls_test::CERTIFICATE, tls_test::KEY);
	auto reactor = ca::io::reactor::make();
	if (!credentials || !reactor)
		return 3;
	auto echo = [](ca::http::exchange& x, const ca::sv::str body) noexcept -> ca::result<void> {
		return x.is_secure() ? x.respond(200U, x.path() == "/ping" ? ca::sv::str{"pong"} : body) : ca::http::refuse(500U);
	};
	auto server = ca::http::make_simple(*reactor, ca::sys::ipv4_endpoint::loopback(0U), echo, {.tls = credentials->identity(), .head_timeout = 100000000, .linger_timeout = 50000000});
	if (!server || !server->start())
		return 4;
	const auto endpoint = server->endpoint();
	if (!endpoint)
		return 5;

	{
		peer p = open(*reactor, *endpoint);
		tls_test::client client{shared.crypto()};
		if (!shake(p, client))
			return 10;
		for (int round = 0; round < 3; ++round) {
			client._text_size = 0U;
			if (!p.say(client.sealed(23U, ca::sv::str{"GET /ping HTTP/1.1\r\nHost: h\r\n\r\n"})))
				return 11;
			for (int i = 0; i < 1000 && !client.text().ends_with("pong"); ++i)
				if (!p.turn() || !take(client))
					return 12;
			if (!client.text().starts_with("HTTP/1.1 200 OK\r\n") || !client.text().ends_with("pong"))
				return 13;
		}
		client._text_size = 0U;
		if (!p.say(client.sealed(23U, ca::sv::str{"POST /echo HTTP/1.1\r\nHost: h\r\nConnection: close\r\nContent-Length: 700000\r\n\r\n"})))
			return 14;
		static ca::byte piece[14000];
		for (ca::usz i = 0U; i < sizeof(piece); ++i)
			piece[i] = static_cast<ca::byte>(i % 251U);
		for (ca::usz at = 0U; at < LARGE; at += sizeof(piece))
			if (!p.say(client.sealed(23U, piece)))
				return 15;
		ca::usz received = 0U;
		ca::usz skipped = 0U;
		for (int i = 0; i < 20000 && client._alert < 0; ++i) {
			if (!p.turn())
				return 16;
			client._text_size = 0U;
			while (whole() != 0U) {
				const ca::usz size = 5U + (static_cast<ca::usz>(incoming[3]) << 8U | incoming[4]);
				client._text_size = 0U;
				if (!client.take(ca::span<const ca::byte>{incoming, size}))
					return 17;
				ca::usz from = 0U;
				if (skipped == 0U) {
					from = client.text().find("\r\n\r\n").value_or(0U) + 4U;
					skipped = from;
				}
				for (ca::usz k = from; k < client._text_size; ++k, ++received)
					if (client._text[k] != piece[received % sizeof(piece)])
						return 18;
				held -= size;
				for (ca::usz k = 0U; k < held; ++k)
					incoming[k] = incoming[k + size];
			}
		}
		if (received != LARGE || client._alert != 0 || !ends(p))
			return 19;
		client.cleanup();
		if (!ca::sys::close(p.fd))
			return 20;
	}
	{
		peer p = open(*reactor, *endpoint);
		tls_test::client client{shared.crypto()};
		http_test::h2_writer out{};
		http_test::h2_reader in{};
		out.hello().request(1U, "GET", "/ping", true).request(3U, "GET", "/ping", true);
		if (!shake(p, client, "h2") || !p.say(client.sealed(23U, out.text)))
			return 21;
		for (int i = 0; i < 1000 && !in.said.contains("3+4. "); ++i) {
			client._text_size = 0U;
			if (!p.turn() || !take(client) || !in.read(client.text()))
				return 22;
		}
		if (!in.said.contains("1:200 content-length=4 1+4. "))
			return 23;
		client.cleanup();
		if (!ca::sys::close(p.fd) || !out.text.cleanup() || !in.cleanup())
			return 24;
	}
	{
		peer p = open(*reactor, *endpoint);
		if (!p.say(ca::sv::str{"GET / HTTP/1.1\r\nHost: h\r\n\r\n"}) || !ends(p) || held != 7U || incoming[0] != 21U || incoming[6] != 10U || !ca::sys::close(p.fd))
			return 30;
	}
	{
		peer p = open(*reactor, *endpoint);
		tls_test::client client{shared.crypto()};
		if (!shake(p, client))
			return 40;
		const ca::span<const ca::byte> record = client.sealed(23U, ca::sv::str{"GET /ping HTTP/1.1\r\n"});
		client._record[8] ^= 1U;
		if (!p.say(record) || !ends(p) || !take(client) || client._alert != 20 || client._text_size != 0U)
			return 41;
		client.cleanup();
		if (!ca::sys::close(p.fd))
			return 42;
	}
	{
		peer p = open(*reactor, *endpoint);
		tls_test::client client{shared.crypto()};
		if (!p.say(client.hello({})))
			return 50;
		for (int i = 0; i < 400 && !ended; ++i)
			(void)p.turn();
		if (!ended || !ca::sys::close(p.fd))
			return 51;
	}
	{
		peer p = open(*reactor, *endpoint);
		tls_test::client client{shared.crypto()};
		if (!shake(p, client) || !ca::sys::close(p.fd))
			return 60;
		client.cleanup();
	}
	for (int i = 0; i < 200 && server->connections() != 0U; ++i)
		if (!reactor->run_once(1000000))
			return 70;
	if (server->connections() != 0U)
		return 71;
	return server->cleanup() && reactor->cleanup() && credentials->cleanup() && openssl->cleanup() ? 0 : 72;
}
