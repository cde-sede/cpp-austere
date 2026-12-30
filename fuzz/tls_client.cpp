// ca::tls::client_engine on arbitrary input: in place of a ServerHello, received whole or in pieces of
// any size, it ends the same way; in place of what follows, and after the handshake, encrypted by a
// server that speaks TLS otherwise. It never takes a server that did not prove itself, never gets
// stuck, and tells why it failed. The cryptography is real.
#include "1-primitives/memory/construct_at.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/alert_of.hpp"
#include "5-collections/tls/client_engine.hpp"
#include "5-collections/tls/credentials.hpp"
#include "5-collections/tls/roots.hpp"
#include "6-resources/tls/openssl.hpp"
#include "fuzz/fuzz.hpp"
#include "tests/tls/authority.hpp"
#include "tests/tls/server.hpp"

namespace {

	using bytes = ca::span<const ca::byte>;
	using engine_type = ca::tls::client_engine<>;

	constexpr ca::sv::str PROTOCOLS[] = {"http/1.1"};

	struct world final {
			ca::tls::identity identity;
			ca::tls::trust trust;
	};

	[[nodiscard]] auto common(void) noexcept -> const world& {
		static auto openssl = ca::tls::openssl::make();
		fuzz::require(openssl.ok(), "libcrypto");
		static auto credentials = ca::tls::credentials<>::make(openssl->crypto(), tls_test::CHAIN, tls_test::CHAIN_KEY);
		static auto roots = ca::tls::roots<>::make(openssl->crypto(), tls_test::ROOT);
		fuzz::require(credentials.ok() && roots.ok(), "credentials");
		static const world held{credentials->identity(), roots->trust()};
		return held;
	}

	/* Feeds input, step bytes at a time; the alert it failed with, or -1. */
	auto feed(engine_type& engine, bytes input, const ca::usz step) noexcept -> int {
		while (!input.empty()) {
			const ca::usz taken = engine.receive(input.prefix(step));
			fuzz::require(taken != 0U || engine.peer_closed(), "stuck with input left");
			if (taken == 0U)
				return -1;
			input = input.without_prefix(taken);
			for (;;) {
				const auto done = engine.advance();
				if (!done) {
					const auto alert = ca::tls::alert_of(done.error());
					fuzz::require(alert.has_value(), "a failure that is no alert");
					fuzz::require(!engine.output().empty() || engine.peer_closed(), "failed without telling");
					return static_cast<int>(*alert);
				}
				if (engine.plaintext().empty())
					break;
				fuzz::require(engine.is_established(), "plaintext before the handshake");
				engine.consume(engine.plaintext().size());
			}
		}
		return -1;
	}

	auto play_raw(const bytes input, const ca::usz step) noexcept -> void {
		int alerts[2] = {};
		for (int i = 0; i < 2; ++i) {
			auto engine = engine_type::make(common().trust, "localhost", PROTOCOLS);
			fuzz::require(engine.ok(), "make");
			alerts[i] = feed(*engine, input, i == 0 ? 40000U : step);
			fuzz::require(!engine->is_established(), "established by chance");
			fuzz::require(engine->cleanup().ok(), "cleanup");
		}
		fuzz::require(alerts[0] == alerts[1], "the end depends on how the input was split");
	}

	/* The input as records of a server: after its hello, or after the whole handshake. */
	auto play_records(fuzz::input in, const bool established, const ca::usz step) noexcept -> void {
		static ca::byte memory[sizeof(tls_test::server)] __attribute__((aligned(16)));
		tls_test::server& server = *ca::construct_at(reinterpret_cast<tls_test::server*>(memory), common().identity, tls_test::server_options{});
		auto engine = engine_type::make(common().trust, "localhost", PROTOCOLS);
		fuzz::require(engine.ok() && server.take(engine->output()), "the hello");
		engine->sent(engine->output().size());
		if (established) {
			fuzz::require(feed(*engine, server.output(), step) == -1 && engine->is_established() && server.take(engine->output()), "the handshake");
			engine->sent(engine->output().size());
		}
		else {
			const bytes said = server.output();
			const ca::usz hello = 5U + (static_cast<ca::usz>(said[3U]) << 8U | said[4U]);
			fuzz::require(feed(*engine, said.prefix(hello), step) == -1, "the server's hello");
			ca::byte* const flight = server._out + hello + 6U;
			const ca::usz size = static_cast<ca::usz>(flight[3U]) << 8U | flight[4U];
			static ca::byte changed[17000];
			ca::tls::impl::record_keys keys{};
			const ca::tls::crypto& crypto = common().identity.crypto();
			fuzz::require(keys.set(crypto, server._cipher, server._server).ok(), "the keys");
			fuzz::require(keys.open(crypto, bytes{flight, 5U}, ca::span<ca::byte>{flight + 5U, size - 16U}, bytes{flight + 5U + size - 16U, 16U}).ok(), "the flight");
			ca::usz length = size - 17U;
			ca::copy_bytes(changed, flight + 5U, length);
			while (!in.empty()) {
				const ca::usz at = in.below(length);
				changed[at] = in.take<ca::u8>();
			}
			const bool same = ca::borrowed_slice<const ca::byte>{bytes{changed, length}} == ca::borrowed_slice<const ca::byte>{bytes{flight + 5U, length}};
			keys.wipe(crypto);
			fuzz::require(server._writes.set(crypto, server._cipher, server._server).ok(), "the keys again");
			server._said = 0U;
			server.sealed(22U, bytes{changed, length});
			(void)feed(*engine, server.output(), step);
			fuzz::require(engine->is_established() == same, "a changed flight was taken, or the right one refused");
			server.cleanup();
			fuzz::require(engine->cleanup().ok(), "cleanup");
			return;
		}
		while (!in.empty()) {
			const ca::u8 type = in.take<ca::u8>();
			const ca::sv::str content = in.text(300U);
			server._said = 0U;
			server.sealed((type & 0x80U) != 0U ? type : static_cast<ca::u8>(21U + type % 3U), content);
			if (feed(*engine, server.output(), step) != -1 || engine->peer_closed())
				break;
			if (type % 3U == 1U && content.size() == 5U && content[0U] == 24)
				fuzz::require(server._writes.update(common().identity.crypto()).ok(), "update");
		}
		server.cleanup();
		fuzz::require(engine->cleanup().ok(), "cleanup");
	}

} // namespace

extern "C" auto LLVMFuzzerTestOneInput(const ca::u8* const data, const ca::usz size) -> int {

	fuzz::input in{data, size};
	const ca::u8 what = static_cast<ca::u8>(in.take<ca::u8>() % 3U);
	const ca::usz step = 1U + in.below(60U);
	if (what == 0U)
		play_raw(in.rest(), step);
	else
		play_records(in, what == 1U, step);
	return 0;
}
