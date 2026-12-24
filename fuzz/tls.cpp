// ca::tls::server_engine on arbitrary input, before and after its handshake: received whole or in
// pieces of any size, it ends the same way with the same plaintext, never gets stuck, and tells the
// peer why it failed. After the handshake, the input is records the client encrypts, so that it
// reaches past the decryption. The cryptography is real but for the key agreement.
#include "1-primitives/memory/construct_at.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/string/str.hpp"
#include "5-collections/tls/credentials.hpp"
#include "5-collections/tls/server_engine.hpp"
#include "6-resources/tls/openssl.hpp"
#include "fuzz/fuzz.hpp"
#include "tests/tls/client.hpp"

namespace {

	using bytes = ca::span<const ca::byte>;

	constexpr ca::sv::str PROTOCOLS[] = {"h2", "http/1.1"};

	struct outcome final {
			ca::str text{};
			int error{0};
			bool established{false};
			bool closed{false};
	};

	[[nodiscard]] auto identity(void) noexcept -> ca::tls::identity {
		static auto openssl = ca::tls::openssl::make();
		fuzz::require(openssl.ok(), "libcrypto");
		static tls_test::shared_crypto shared{openssl->crypto()};
		static auto credentials = ca::tls::credentials<>::make(shared.crypto(), tls_test::CERTIFICATE, tls_test::KEY);
		fuzz::require(credentials.ok(), "credentials");
		return credentials->identity();
	}

	/* Feeds input, step bytes at a time; false once the engine failed. */
	auto feed(ca::tls::server_engine<>& engine, tls_test::client* const client, bytes input, const ca::usz step, outcome& out) noexcept -> bool {
		while (!input.empty()) {
			const ca::usz taken = engine.receive(input.prefix(step < input.size() ? step : input.size()));
			fuzz::require(taken != 0U || engine.peer_closed(), "stuck with input left");
			if (taken == 0U)
				return true;
			input = input.without_prefix(taken);
			for (;;) {
				const auto done = engine.advance();
				const bytes said = engine.output();
				if (client != nullptr)
					fuzz::require(client->take(said), "the client cannot read the output");
				engine.sent(said.size());
				if (!done) {
					out.error = done.error().code();
					fuzz::require(!said.empty() || engine.peer_closed(), "failed without telling");
					return false;
				}
				const bytes text = engine.plaintext();
				if (text.empty())
					break;
				fuzz::require(engine.is_established(), "plaintext before the handshake");
				fuzz::require(static_cast<bool>(out.text.append(ca::sv::str{reinterpret_cast<const char*>(text.data()), text.size()})), "append");
				engine.consume(text.size());
			}
		}
		return true;
	}

	/* The input as it is. */
	auto play_raw(const bytes input, const ca::usz step, outcome& out) noexcept -> void {
		auto engine = ca::tls::server_engine<>::make(identity(), PROTOCOLS);
		fuzz::require(engine.ok(), "make");
		(void)feed(*engine, nullptr, input, step, out);
		out.established = engine->is_established();
		out.closed = engine->peer_closed();
		fuzz::require(!out.established, "established by chance");
		fuzz::require(engine->cleanup().ok(), "cleanup");
	}

	/* The input as records after the handshake: a type, a padding, a size, the content. */
	auto play_records(fuzz::input in, const ca::usz step, outcome& out) noexcept -> void {
		const ca::tls::identity who = identity();
		auto engine = ca::tls::server_engine<>::make(who, PROTOCOLS);
		fuzz::require(engine.ok(), "make");
		static ca::byte memory[sizeof(tls_test::client)] __attribute__((aligned(16)));
		tls_test::client& client = *ca::construct_at(reinterpret_cast<tls_test::client*>(memory), who.crypto());
		fuzz::require(feed(*engine, &client, client.hello({}), step, out) && feed(*engine, &client, client.finished(), step, out) && engine->is_established(), "the handshake");
		while (!in.empty()) {
			const ca::u8 type = in.take<ca::u8>();
			const ca::usz padding = in.take<ca::u8>();
			const ca::sv::str content = in.text(300U);
			const bytes text = content;
			if (!feed(*engine, &client, client.sealed((type & 0x80U) != 0U ? type : static_cast<ca::u8>(21U + type % 3U), text, padding), step, out))
				break;
			if (type % 3U == 1U && text.size() == 5U && text[0U] == 24U)
				fuzz::require(client._writes.update(who.crypto()).ok(), "update");
			client._text_size = 0U;
			const ca::usz sent = engine->send(text);
			fuzz::require(sent == text.size(), "send");
			fuzz::require(client.take(engine->output()) && client.text() == content, "what was sent is not what was received");
			engine->sent(engine->output().size());
			if (engine->peer_closed())
				break;
		}
		client.cleanup();
		out.closed = engine->peer_closed();
		fuzz::require(engine->cleanup().ok(), "cleanup");
	}

} // namespace

extern "C" auto LLVMFuzzerTestOneInput(const ca::u8* const data, const ca::usz size) -> int {

	fuzz::input in{data, size};
	const bool records = (in.take<ca::u8>() & 1U) != 0U;
	const ca::usz step = 1U + in.below(60U);
	outcome outs[2]{};
	for (int i = 0; i < 2; ++i) {
		fuzz::input copy = in;
		if (records)
			play_records(copy, i == 0 ? 40000U : step, outs[i]);
		else
			play_raw(copy.rest(), i == 0 ? 40000U : step, outs[i]);
	}
	fuzz::require(outs[0].error == outs[1].error && outs[0].closed == outs[1].closed, "the end depends on how the input was split");
	fuzz::require(outs[0].text.view() == outs[1].text.view(), "the plaintext depends on how the input was split");
	fuzz::require(outs[0].text.cleanup() && outs[1].text.cleanup(), "cleanup");
	return 0;
}
