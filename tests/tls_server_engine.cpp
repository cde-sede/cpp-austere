// expect: exit 0
// ca::tls::server_engine against a small client: the handshake whole and byte by byte, with both
// ciphers and groups, retried, with early data skipped; data both ways, padded, larger than a
// record; key updates; closing; and what is refused, with its alert.
#include "5-collections/tls/alert_of.hpp"
#include "5-collections/tls/credentials.hpp"
#include "5-collections/tls/server_engine.hpp"
#include "6-resources/tls/openssl.hpp"
#include "tls/client.hpp"

namespace {

	using engine_type = ca::tls::server_engine<>;
	using client_type = tls_test::client;
	using bytes = ca::span<const ca::byte>;

	constexpr ca::sv::str PROTOCOLS[] = {"h2", "http/1.1"};

	/* Gives the engine input, step bytes at a time; what it says is added to said. */
	[[nodiscard]] auto feed(engine_type& engine, bytes input, const ca::usz step, char* const said, ca::usz& size) noexcept -> ca::result<void> {
		while (!input.empty()) {
			const ca::usz taken = engine.receive(input.prefix(step < input.size() ? step : input.size()));
			input = input.without_prefix(taken);
			for (;;) {
				const auto done = engine.advance();
				if (!done)
					return done.propagate();
				const bytes text = engine.plaintext();
				if (text.empty())
					break;
				ca::copy_bytes(said + size, text.data(), text.size());
				size += text.size();
				engine.consume(text.size());
			}
		}
		return {};
	}

	[[nodiscard]] auto collect(engine_type& engine, client_type& client) noexcept -> bool {
		const bytes out = engine.output();
		const bool taken = client.take(out);
		engine.sent(out.size());
		return taken;
	}

	[[nodiscard]] auto establish(engine_type& engine, client_type& client, const tls_test::hello_options& options, const ca::usz step) noexcept -> bool {
		char said[64];
		ca::usz size = 0U;
		if (!feed(engine, client.hello(options), step, said, size))
			return false;
		if (options.early_data) {
			ca::byte junk[600] = {};
			if (!feed(engine, client.plain(23U, junk), step, said, size))
				return false;
		}
		if (!collect(engine, client))
			return false;
		if (client._retry) {
			tls_test::hello_options again = options;
			again.share = 29U;
			again.early_data = false;
			if (!feed(engine, client.hello(again), step, said, size) || !collect(engine, client))
				return false;
		}
		if (!client._flown || engine.is_established() || engine.send(ca::sv::str{"early"}) != 0U)
			return false;
		const ca::byte change[1] = {1U};
		if (!feed(engine, client.plain(20U, change), step, said, size) || !feed(engine, client.finished(), step, said, size))
			return false;
		return engine.is_established() && size == 0U;
	}

	auto talk(const ca::tls::identity& identity, const tls_test::hello_options& options, const ca::usz step) noexcept -> int {
		auto made = engine_type::make(identity, PROTOCOLS);
		if (!made)
			return 1;
		engine_type engine{ca::move(*made)};
		client_type client{identity.crypto()};
		if (!establish(engine, client, options, step) || engine.protocol() != options.protocol)
			return 2;
		static char said[40000];
		ca::usz size = 0U;
		if (!feed(engine, client.sealed(23U, ca::sv::str{"hello"}), step, said, size) || !feed(engine, client.sealed(23U, ca::sv::str{""}, 7U), step, said, size))
			return 3;
		if (!feed(engine, client.sealed(23U, ca::sv::str{" world"}, 100U), step, said, size) || ca::sv::str{said, size} != ca::sv::str{"hello world"})
			return 4;
		const ca::byte update[5] = {24U, 0U, 0U, 1U, 1U};
		if (!feed(engine, client.sealed(22U, bytes{update, 2U}), step, said, size) || !feed(engine, client.sealed(22U, bytes{update + 2U, 3U}), step, said, size))
			return 5;
		if (!client._writes.update(client._crypto) || !feed(engine, client.sealed(23U, ca::sv::str{"!"}), step, said, size) || size != 12U)
			return 6;
		static ca::byte large[30000];
		for (ca::usz i = 0U; i < sizeof(large); ++i)
			large[i] = static_cast<ca::byte>(i * 7U);
		ca::usz at = 0U;
		while (at != sizeof(large)) {
			const ca::usz sent = engine.send(bytes{large, sizeof(large)}.without_prefix(at));
			if (sent == 0U || !collect(engine, client))
				return 7;
			at += sent;
		}
		if (client._updates != 1 || client._text_size != sizeof(large))
			return 8;
		for (ca::usz i = 0U; i < sizeof(large); ++i)
			if (client._text[i] != large[i])
				return 9;
		engine.close();
		engine.close();
		if (engine.send(ca::sv::str{"more"}) != 0U || !collect(engine, client) || client._alert != 0 || engine.peer_closed())
			return 10;
		const ca::byte notice[2] = {1U, 0U};
		if (!feed(engine, client.sealed(21U, notice), step, said, size) || !engine.peer_closed() || !engine.input_window().empty())
			return 11;
		client.cleanup();
		return engine.cleanup() && engine.cleanup() ? 0 : 12;
	}

	/* The alert an engine fails with for a hello of options, and that it is told. */
	auto refusal(const ca::tls::identity& identity, const tls_test::hello_options& options, const ca::tls::alert expected) noexcept -> bool {
		auto engine = engine_type::make(identity, PROTOCOLS);
		if (!engine)
			return false;
		client_type client{identity.crypto()};
		char said[1];
		ca::usz size = 0U;
		const auto done = feed(*engine, client.hello(options), 1000U, said, size);
		const auto again = engine->advance();
		const bool told = !done && ca::tls::alert_of(done.error()).value_or(ca::tls::alert::close_notify) == expected && !again && collect(*engine, client) && client._alert == static_cast<int>(expected);
		client.cleanup();
		return engine->cleanup() && told;
	}

	/* The same for a record sent once established. */
	auto breach(const ca::tls::identity& identity, const ca::byte type, const bytes content, const ca::tls::alert expected, const bool damaged = false) noexcept -> bool {
		auto engine = engine_type::make(identity, PROTOCOLS);
		if (!engine)
			return false;
		client_type client{identity.crypto()};
		char said[64];
		ca::usz size = 0U;
		if (!establish(*engine, client, {}, 1000U))
			return false;
		const bytes record = client.sealed(type, content);
		if (damaged)
			client._record[record.size() - 1U] ^= 1U;
		const auto done = feed(*engine, record, 1000U, said, size);
		const bool told = !done && ca::tls::alert_of(done.error()).value_or(ca::tls::alert::close_notify) == expected && collect(*engine, client) && client._alert == static_cast<int>(expected);
		client.cleanup();
		return engine->cleanup() && told;
	}

	auto refusals(const ca::tls::identity& identity) noexcept -> int {
		using enum ca::tls::alert;
		if (!refusal(identity, {.version = 0x0303U}, protocol_version))
			return 60;
		if (!refusal(identity, {.cipher = 0x1303U + 1U}, handshake_failure))
			return 61;
		if (!refusal(identity, {.scheme = 0x0804U}, handshake_failure))
			return 62;
		if (!refusal(identity, {.protocol = "spdy"}, no_application_protocol))
			return 63;
		const ca::byte bad_update[5] = {24U, 0U, 0U, 1U, 2U};
		const ca::byte hello[5] = {1U, 0U, 0U, 1U, 0U};
		const ca::byte two[10] = {24U, 0U, 0U, 1U, 0U, 24U, 0U, 0U, 1U, 0U};
		if (!breach(identity, 22U, bad_update, illegal_parameter))
			return 64;
		if (!breach(identity, 22U, hello, unexpected_message))
			return 65;
		if (!breach(identity, 22U, two, unexpected_message))
			return 66;
		if (!breach(identity, 23U, hello, bad_record_mac, true))
			return 67;
		if (!breach(identity, 0U, bytes{}, unexpected_message))
			return 68;
		if (!breach(identity, 21U, hello, decode_error))
			return 69;

		auto engine = engine_type::make(identity);
		if (!engine)
			return 74;
		client_type client{identity.crypto()};
		char said[1];
		ca::usz size = 0U;
		if (!feed(*engine, client.hello({}), 1000U, said, size) || !collect(*engine, client))
			return 70;
		client._client._bytes[0] ^= 1U;
		const auto done = feed(*engine, client.finished(), 1000U, said, size);
		if (done || ca::tls::alert_of(done.error()).value_or(close_notify) != decrypt_error || engine->is_established())
			return 71;
		client.cleanup();
		if (!engine->cleanup())
			return 72;
		const ca::tls::identity none{};
		const auto unmade = engine_type::make(none);
		return !unmade && unmade.error() == ca::errc::invalid_argument ? 0 : 73;
	}

} // namespace

auto main(void) -> int {
	auto openssl = ca::tls::openssl::make();
	if (!openssl)
		return openssl.error().cleanup() ? 1 : 2;
	tls_test::shared_crypto shared{openssl->crypto()};
	auto credentials = ca::tls::credentials<>::make(shared.crypto(), tls_test::CERTIFICATE, tls_test::KEY);
	if (!credentials)
		return 3;
	const ca::tls::identity identity = credentials->identity();
	const tls_test::hello_options cases[] = {
		{}, {.cipher = 0x1303U, .protocol = "http/1.1"}, {.share = 23U, .protocol = "h2"}, {.share = 0U}, {.early_data = true}, {.share = 0U, .early_data = true}};
	int number = 100;
	for (const tls_test::hello_options& options : cases) {
		for (const ca::usz step : {ca::usz{1U}, ca::usz{37U}, ca::usz{20000U}}) {
			const int failed = talk(identity, options, step);
			if (failed != 0)
				return number + failed;
		}
		number += 20;
	}
	const int failed = refusals(identity);
	if (failed != 0)
		return failed;
	return credentials->cleanup() && openssl->cleanup() ? 0 : 4;
}
