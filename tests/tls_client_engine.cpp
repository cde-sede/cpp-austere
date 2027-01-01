// expect: exit 0
// ca::tls::client_engine: against ca::tls::server_engine, whole and byte by byte; against a scripted
// server that asks for another hello, for a certificate, cuts its records anywhere, sends tickets and
// key updates; which certificates and names are refused; every wrong answer, with its alert. And a
// server with an RSA key (tests/tls/rsa.hpp), whose signature ca makes itself.
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/alert_of.hpp"
#include "5-collections/tls/client_engine.hpp"
#include "5-collections/tls/credentials.hpp"
#include "5-collections/tls/roots.hpp"
#include "5-collections/tls/server_engine.hpp"
#include "5-collections/tls/native.hpp"
#include "tls/authority.hpp"
#include "tls/rsa.hpp"
#include "tls/server.hpp"

namespace {

	using client_type = ca::tls::client_engine<>;
	using server_type = ca::tls::server_engine<>;
	using credentials = ca::tls::credentials<>;
	using bytes = ca::span<const ca::byte>;
	using script = tls_test::server_options;

	constexpr ca::sv::str BOTH[] = {"h2", "http/1.1"};
	constexpr ca::sv::str ONE[] = {"http/1.1"};

	[[nodiscard]] auto text_of(const bytes b) noexcept -> ca::sv::str {
		return ca::sv::str{reinterpret_cast<const char*>(b.data()), b.size()};
	}

	/* Moves what from says to to, step bytes at a time. */
	template <typename F, typename T>
	[[nodiscard]] auto move(F& from, T& to, const ca::usz step) noexcept -> ca::result<void> {
		while (!from.output().empty()) {
			const ca::usz taken = to.receive(from.output().prefix(step));
			from.sent(taken);
			const auto done = to.advance();
			if (!done)
				return done;
			if (taken == 0U)
				break;
		}
		return {};
	}

	/* Two engines of ca, over real key exchanges. */
	auto pair(const ca::tls::trust& trust, const ca::tls::identity& identity, const ca::usz step) noexcept -> int {
		auto c = client_type::make(trust, "localhost", BOTH);
		auto s = server_type::make(identity, ONE);
		if (!c || !s || c->output().empty() || c->is_established() || c->send(ca::sv::str{"early"}) != 0U)
			return 1;
		client_type client{ca::move(*c)};
		for (int i = 0; i < 3; ++i)
			if (!move(client, *s, step) || !move(*s, client, step))
				return 2;
		if (!client.is_established() || !s->is_established() || client.protocol() != "http/1.1" || s->protocol() != "http/1.1")
			return 3;
		static ca::byte large[16000] = {};
		large[15999] = 7U;
		if (client.send(ca::sv::str{"ask"}) != 3U || !move(client, *s, step) || text_of(s->plaintext()) != "ask")
			return 4;
		s->consume(3U);
		if (s->send(large) != sizeof(large) || !move(*s, client, step) || client.plaintext().size() != sizeof(large) || client.plaintext()[15999U] != 7U)
			return 5;
		client.consume(sizeof(large));
		client.close();
		if (!move(client, *s, step) || !s->peer_closed() || s->send(ca::sv::str{"bye"}) != 3U || !move(*s, client, step) || text_of(client.plaintext()) != "bye" || client.peer_closed())
			return 6;
		client.consume(3U);
		s->close();
		if (!move(*s, client, step) || !client.peer_closed())
			return 7;
		return c->cleanup() && client.cleanup() && client.cleanup() && s->cleanup() ? 0 : 8;
	}

	struct outcome final {
			int alert{-1};
			int told{-1};
			bool established{false};
			bool agreed{false};
	};

	/* What comes of a handshake with a scripted server, and of a few words after it. */
	auto play(const ca::tls::trust& trust, const ca::tls::identity& identity, const script& options, const ca::sv::str name = "localhost", const ca::usz step = 100000U) noexcept -> outcome {
		static ca::byte memory[sizeof(tls_test::server)] __attribute__((aligned(16)));
		tls_test::server& server = *ca::construct_at(reinterpret_cast<tls_test::server*>(memory), identity, options);
		auto client = client_type::make(trust, name, ONE);
		outcome out{};
		if (!client)
			return out;
		const auto exchange = [&](void) noexcept -> bool {
			for (int i = 0; i < 6; ++i) {
				if (!server.take(client->output()))
					return false;
				client->sent(client->output().size());
				bytes said = server.output();
				while (!said.empty()) {
					const ca::usz taken = client->receive(said.prefix(step));
					said = said.without_prefix(taken);
					const auto done = client->advance();
					if (!done) {
						const auto alert = ca::tls::alert_of(done.error());
						out.alert = alert ? static_cast<int>(*alert) : 1000;
						(void)server.take(client->output());
						out.told = server._alert;
						return false;
					}
				}
				server._said = 0U;
			}
			return true;
		};
		if (exchange()) {
			out.established = client->is_established() && server._finished && server._certificate == options.asks && client->protocol() == options.protocol;
			const ca::byte ticket[8] = {4U, 0U, 0U, 4U, 1U, 2U, 3U, 4U};
			ca::byte tickets[16];
			ca::copy_bytes(tickets, ticket, 8U);
			ca::copy_bytes(tickets + 8U, ticket, 8U);
			server.sealed(22U, tickets);
			server.update();
			server.sealed(23U, ca::sv::str{"hello"});
			out.agreed = client->send(ca::sv::str{"one"}) == 3U && exchange() && text_of(client->plaintext()) == "hello" && server._updates == 1
				&& client->send(ca::sv::str{"two"}) == 3U && exchange() && server.text() == "onetwo";
		}
		server.cleanup();
		if (!client->cleanup())
			out.established = false;
		return out;
	}

	[[nodiscard]] auto fine(const outcome& o) noexcept -> bool {
		return o.established && o.agreed && o.alert == -1;
	}

	/* Failed with alert, and told the server so. */
	[[nodiscard]] auto fails(const outcome& o, const int alert) noexcept -> bool {
		return !o.established && o.alert == alert && o.told == alert;
	}

	auto good(const ca::tls::trust& trust, const ca::tls::identity& identity) noexcept -> int {
		static char cookie[4097];
		ca::fill_bytes(cookie, 'c', sizeof(cookie));
		const ca::usz steps[] = {1U, 7U, 100000U};
		for (const ca::usz step : steps) {
			if (!fine(play(trust, identity, {}, "localhost", step)))
				return 20;
			if (!fine(play(trust, identity, {.cipher = 0x1303U, .protocol = "http/1.1", .record = 50U}, "localhost", step)))
				return 21;
			if (!fine(play(trust, identity, {.retries = 1}, "localhost", step)))
				return 22;
			if (!fine(play(trust, identity, {.retries = 1, .cookie = "crumbs", .asks = true, .record = 1U}, "localhost", step)))
				return 23;
		}
		if (!fine(play(trust, identity, {.retries = 1, .retry_group = 0U, .cookie = ca::sv::str{cookie, 4096U}})))
			return 24;
		if (!fine(play(trust, identity, {}, "127.0.0.1")) || !fine(play(trust, identity, {}, "a.wild.test")) || !fine(play(trust, identity, {}, "LocalHost")))
			return 25;
		if (!fine(play(trust, identity, {.extension = 0U, .asks = true})) || !fine(play(trust, identity, {.extension = 10U})))
			return 26;
		if (!fails(play(trust, identity, {.retries = 1, .cookie = ca::sv::str{cookie, 4097U}}), 40))
			return 27;
		return 0;
	}

	/* Servers that do not prove who they are. */
	auto strangers(const ca::tls::crypto& crypto, const ca::tls::trust& trust, const ca::tls::identity& identity) noexcept -> int {
		for (const ca::sv::str name : {ca::sv::str{"example.org"}, ca::sv::str{"a.b.wild.test"}, ca::sv::str{"wild.test"}, ca::sv::str{"127.0.0.2"}, ca::sv::str{"::1"}, ca::sv::str{"localhos"}, ca::sv::str{"localhost.org"}})
			if (!fails(play(trust, identity, {}, name), 42))
				return 30;
		auto others = ca::tls::roots<>::make(crypto, tls_test::OTHER_ROOT);
		if (!others || !fails(play(others->trust(), identity, {}), 48) || !others->add(tls_test::ROOT) || !fine(play(others->trust(), identity, {})) || !others->cleanup())
			return 31;
		auto old = credentials::make(crypto, tls_test::OLD_CHAIN, tls_test::OLD_KEY);
		if (!old || !fails(play(trust, old->identity(), {}), 45) || !old->cleanup())
			return 32;
		auto nameless = credentials::make(crypto, tls_test::NAMELESS_CHAIN, tls_test::CHAIN_KEY);
		if (!nameless || !fails(play(trust, nameless->identity(), {}), 42) || !nameless->cleanup())
			return 33;
		auto client = credentials::make(crypto, tls_test::CLIENT_CHAIN, tls_test::CLIENT_KEY);
		if (!client || !fails(play(trust, client->identity(), {}), 42) || !client->cleanup())
			return 34;
		auto stolen = credentials::make(crypto, tls_test::CHAIN, tls_test::CLIENT_KEY);
		if (!stolen || !fails(play(trust, stolen->identity(), {}), 51) || !stolen->cleanup())
			return 35;
		if (!fails(play(trust, identity, {.wrong_signature = true}), 51) || !fails(play(trust, identity, {.wrong_finished = true}), 51))
			return 36;
		if (!fails(play(trust, identity, {.skips_certificate = true}), 10))
			return 37;
		if (!fails(play(trust, identity, {.scheme = 0x0804U}), 51) || !fails(play(trust, identity, {.scheme = 0x0503U}), 51) || !fails(play(trust, identity, {.scheme = 0x0401U}), 47) || !fails(play(trust, identity, {.scheme = 0x0203U}), 47))
			return 38;
		return 0;
	}

	/* Servers that break the protocol. */
	auto broken(const ca::tls::trust& trust, const ca::tls::identity& identity) noexcept -> int {
		if (!fails(play(trust, identity, {.version = 0U}), 70) || !fails(play(trust, identity, {.version = 0x0303U}), 47))
			return 40;
		if (!fails(play(trust, identity, {.cipher = 0x1302U}), 47) || !fails(play(trust, identity, {.wrong_session = true}), 47))
			return 41;
		if (!fails(play(trust, identity, {.group = 23U}), 47) || !fails(play(trust, identity, {.group = 24U}), 47))
			return 42;
		if (!fails(play(trust, identity, {.retries = 2}), 10) || !fails(play(trust, identity, {.retries = 1, .retry_group = 29U}), 47) || !fails(play(trust, identity, {.retries = 1, .retry_group = 24U}), 47) || !fails(play(trust, identity, {.retries = 1, .retry_group = 0U}), 47))
			return 43;
		if (!fails(play(trust, identity, {.hello_extension = 41U}), 110) || !fails(play(trust, identity, {.hello_extension = 43U}), 50) || !fails(play(trust, identity, {.hello_extension = 44U}), 110))
			return 44;
		if (!fails(play(trust, identity, {.extension = 42U}), 110) || !fails(play(trust, identity, {.protocol = "h2"}), 47))
			return 45;
		if (!fails(play(trust, identity, {.joins_hello = true}), 10))
			return 46;
		return 0;
	}

	/* What comes in place of a ServerHello, or cuts the connection. */
	auto noise(const ca::tls::trust& trust) noexcept -> int {
		const auto says = [&trust](const bytes said) noexcept -> int {
			auto client = client_type::make(trust, "localhost");
			if (!client || client->receive(said) != said.size())
				return -2;
			const auto done = client->advance();
			const int alert = done ? (client->peer_closed() ? -3 : -1) : static_cast<int>(ca::tls::alert_of(done.error()).value_or(ca::tls::alert::internal_error));
			return client->cleanup() ? alert : -4;
		};
		const ca::byte refusal[7] = {21U, 3U, 3U, 0U, 2U, 2U, 112U};
		const ca::byte closed[7] = {21U, 3U, 3U, 0U, 2U, 1U, 0U};
		const ca::byte data[6] = {23U, 3U, 3U, 0U, 1U, 0U};
		const ca::byte finished[9] = {22U, 3U, 3U, 0U, 4U, 20U, 0U, 0U, 0U};
		const ca::byte empty[9] = {22U, 3U, 3U, 0U, 4U, 2U, 0U, 0U, 0U};
		if (says(refusal) != 112 || says(closed) != -3 || says(data) != 10 || says(finished) != 10 || says(empty) != 50 || says(ca::sv::str{"HTTP/1.1 400 Bad Request\r\n\r\n"}) != 10)
			return 50;
		return 0;
	}

	auto refused(const ca::tls::crypto& crypto, const ca::tls::trust& trust) noexcept -> int {
		const auto refuses = [](const ca::tls::trust& t, const ca::sv::str name, const ca::borrowed_slice<const ca::sv::str> protocols = {}) noexcept -> bool {
			const auto made = client_type::make(t, name, protocols);
			return !made && made.error() == ca::errc::invalid_argument;
		};
		static char longest[254];
		ca::fill_bytes(longest, 'a', sizeof(longest));
		const ca::sv::str none[] = {""};
		const ca::sv::str many[] = {ca::sv::str{longest, 250U}, ca::sv::str{longest, 250U}, ca::sv::str{longest, 250U}};
		if (!refuses(ca::tls::trust{}, "localhost") || !refuses(trust, "") || !refuses(trust, "a b") || !refuses(trust, "localhost.") || !refuses(trust, ca::sv::str{"localhost\0.org", 14U}) || !refuses(trust, ca::sv::str{longest, 254U}))
			return 60;
		if (!refuses(trust, "localhost", none) || !refuses(trust, "localhost", many))
			return 61;
		for (const ca::sv::str pem : {ca::sv::str{""}, ca::sv::str{"no pem"}, ca::sv::str{tls_test::CHAIN_KEY}, ca::sv::str{"-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n"}}) {
			const auto made = ca::tls::roots<>::make(crypto, pem);
			if (made || made.error() != ca::errc::invalid_argument)
				return 62;
		}
		auto system = ca::tls::roots<>::system(crypto);
		return system && system->trust().holds() && system->cleanup() && system->cleanup() ? 0 : 63;
	}

} // namespace

auto main(void) -> int {
	ca::tls::native native;
	const ca::tls::crypto crypto = native.crypto();
	auto held = credentials::make(crypto, tls_test::CHAIN, tls_test::CHAIN_KEY);
	auto roots = ca::tls::roots<>::make(crypto, tls_test::ROOT);
	if (!held || !roots)
		return 3;
	const ca::tls::trust trust = roots->trust();
	int failed = pair(trust, held->identity(), 100000U);
	if (failed == 0)
		failed = pair(trust, held->identity(), 1U);
	if (failed == 0)
		failed = good(trust, held->identity());
	if (failed == 0)
		failed = strangers(crypto, trust, held->identity());
	if (failed == 0)
		failed = broken(trust, held->identity());
	if (failed == 0)
		failed = noise(trust);
	if (failed == 0)
		failed = refused(crypto, trust);
	auto rsa_held = credentials::make(crypto, tls_test::RSA_CHAIN, tls_test::RSA_KEY);
	auto rsa_roots = ca::tls::roots<>::make(crypto, tls_test::RSA_ROOT);
	if (!rsa_held || !rsa_roots)
		return 5;
	if (failed == 0 && (failed = pair(rsa_roots->trust(), rsa_held->identity(), 100000U)) != 0)
		failed += 200;
	if (failed == 0 && pair(trust, rsa_held->identity(), 100000U) == 0)
		failed = 6;
	if (!rsa_roots->cleanup() || !rsa_held->cleanup())
		return 7;
	return roots->cleanup() && held->cleanup() ? failed : 4;
}
