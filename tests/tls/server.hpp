// A TLS 1.3 server that can be told to be wrong, for trying ca::tls::client_engine. Its keys come from
// ca's own key schedule and its cryptography from the crypto of its identity.
#ifndef ca_tests_tls_server_hpp
#define ca_tests_tls_server_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/identity.hpp"
#include "5-collections/tls/impl/byte_reader.hpp"
#include "5-collections/tls/impl/byte_writer.hpp"
#include "5-collections/tls/impl/client_hello.hpp"
#include "5-collections/tls/impl/handshake_message.hpp"
#include "5-collections/tls/impl/key_schedule.hpp"
#include "5-collections/tls/impl/record_keys.hpp"
#include "5-collections/tls/impl/transcript.hpp"

namespace tls_test {

	struct server_options final {
			int retries{0};
			ca::u32 retry_group{23U};
			ca::sv::str cookie{};
			ca::u32 cipher{0x1301U};
			ca::u32 version{0x0304U};
			ca::u32 group{0U};
			ca::u32 hello_extension{0U};
			ca::u32 extension{0U};
			ca::sv::str protocol{};
			ca::u32 scheme{0U};
			bool wrong_session{false};
			bool asks{false};
			bool skips_certificate{false};
			bool wrong_signature{false};
			bool wrong_finished{false};
			bool joins_hello{false};
			ca::usz record{16000U};
	};

	class server final {

		public:

			using bytes = ca::span<const ca::byte>;

			ca::tls::identity _identity;
			server_options _options;
			ca::tls::impl::transcript _transcript{};
			ca::tls::impl::record_keys _reads{};
			ca::tls::impl::record_keys _writes{};
			ca::tls::impl::secret _client{};
			ca::tls::impl::secret _server{};
			ca::tls::impl::secret _client_traffic{};
			ca::tls::cipher _cipher{};
			ca::byte _in[40000];
			ca::usz _held{0U};
			ca::byte _out[60000];
			ca::usz _said{0U};
			ca::byte _text[20000];
			ca::usz _text_size{0U};
			ca::byte _names[300];
			ca::usz _names_size{0U};
			int _alert{-1};
			int _hellos{0};
			int _updates{0};
			bool _certificate{false};
			bool _finished{false};

			server(const ca::tls::identity& identity, const server_options& options) noexcept
			: _identity{identity}, _options{options}, _cipher{static_cast<ca::tls::cipher>(options.cipher)} {
				_transcript.begin(_identity.crypto());
			}

			auto cleanup(void) noexcept -> void {
				_reads.wipe(_identity.crypto());
				_writes.wipe(_identity.crypto());
			}

			[[nodiscard]] auto text(void) const noexcept -> ca::sv::str {
				return ca::sv::str{reinterpret_cast<const char*>(_text), _text_size};
			}

			/* What to give the client, until said() is told it took it. */
			[[nodiscard]] auto output(void) const noexcept -> bytes {
				return bytes{_out, _said};
			}

			auto plain(const ca::byte type, const bytes content) noexcept -> void {
				ca::tls::impl::byte_writer w{_out + _said};
				w.number(type, 1U);
				w.number(0x0303U, 2U);
				w.number(static_cast<ca::u32>(content.size()), 2U);
				w.bytes(content);
				_said += w.written().size();
			}

			auto sealed(const ca::byte type, const bytes content) noexcept -> void {
				ca::byte* const at = _out + _said;
				ca::tls::impl::byte_writer w{at};
				w.number(23U, 1U);
				w.number(0x0303U, 2U);
				w.number(static_cast<ca::u32>(content.size() + 17U), 2U);
				w.bytes(content);
				w.number(type, 1U);
				(void)_writes.seal(_identity.crypto(), bytes{at, 5U}, ca::span<ca::byte>{at + 5U, content.size() + 1U}, ca::span<ca::byte>{w.end(), 16U});
				_said += content.size() + 22U;
			}

			/* Tells the client the keys change, and asks for the same. */
			auto update(void) noexcept -> void {
				const ca::byte message[5] = {24U, 0U, 0U, 1U, 1U};
				this->sealed(22U, message);
				(void)_writes.update(_identity.crypto());
			}

			/* Takes what the client says; false for what is wrong. */
			[[nodiscard]] auto take(const bytes said) noexcept -> bool {
				ca::copy_bytes(_in + _held, said.data(), said.size());
				_held += said.size();
				ca::usz at = 0U;
				while (_held - at >= 5U) {
					const ca::usz size = static_cast<ca::usz>(_in[at + 3U]) << 8U | _in[at + 4U];
					if (_held - at < size + 5U)
						break;
					if (!this->take_record(_in + at, size))
						return false;
					at += size + 5U;
				}
				for (ca::usz i = at; i < _held; ++i)
					_in[i - at] = _in[i];
				_held -= at;
				return true;
			}

			[[nodiscard]] auto take_record(ca::byte* const header, ca::usz size) noexcept -> bool {
				ca::byte* const text = header + 5U;
				ca::byte type = header[0];
				if (type == 20U)
					return true;
				if (type == 23U) {
					size -= 16U;
					if (!_reads.open(_identity.crypto(), bytes{header, 5U}, ca::span<ca::byte>{text, size}, bytes{text + size, 16U}))
						return false;
					type = text[--size];
				}
				if (type == 21U)
					_alert = text[1];
				else if (type == 23U) {
					ca::copy_bytes(_text + _text_size, text, size);
					_text_size += size;
				}
				else
					return this->take_messages(bytes{text, size});
				return true;
			}

			[[nodiscard]] auto take_messages(bytes messages) noexcept -> bool {
				while (!messages.empty()) {
					const ca::usz size = 4U + (static_cast<ca::usz>(messages[2U]) << 8U | messages[3U]);
					const bytes message = messages.prefix(size);
					messages = messages.without_prefix(size);
					switch (message[0U]) {
					case 1U:
						if (!this->answer(message))
							return false;
						break;
					case 11U:
						_certificate = true;
						_transcript.add(_identity.crypto(), message);
						break;
					case 20U:
						if (!ca::tls::impl::same_secret(_transcript.finished_mac(_identity.crypto(), _client), message.without_prefix(4U)) || !_reads.set(_identity.crypto(), _cipher, _client_traffic))
							return false;
						_finished = true;
						break;
					case 24U:
						++_updates;
						if (!_reads.update(_identity.crypto()))
							return false;
						break;
					default:
						return false;
					}
				}
				return true;
			}

			auto put_hello(ca::tls::impl::byte_writer& w, const bytes random, const ca::tls::impl::client_hello& hello, const bool retry, const ca::u32 group, const bytes share) noexcept -> void {
				w.number(2U, 1U);
				const ca::usz whole = w.open(3U);
				w.number(0x0303U, 2U);
				w.bytes(random);
				w.number(static_cast<ca::u32>(hello._session.size()), 1U);
				w.bytes(hello._session);
				if (_options.wrong_session)
					w.end()[-1] ^= 1U;
				w.number(_options.cipher, 2U);
				w.number(0U, 1U);
				const ca::usz all = w.open(2U);
				if (_options.version != 0U) {
					w.number(43U, 2U);
					w.number(2U, 2U);
					w.number(_options.version, 2U);
				}
				if (group != 0U) {
					w.number(51U, 2U);
					const ca::usz extension = w.open(2U);
					w.number(group, 2U);
					if (!retry) {
						w.number(static_cast<ca::u32>(share.size()), 2U);
						w.bytes(share);
					}
					w.close(extension, 2U);
				}
				if (retry && !_options.cookie.empty()) {
					w.number(44U, 2U);
					w.number(static_cast<ca::u32>(_options.cookie.size() + 2U), 2U);
					w.number(static_cast<ca::u32>(_options.cookie.size()), 2U);
					w.bytes(_options.cookie);
				}
				if (_options.hello_extension != 0U) {
					w.number(_options.hello_extension, 2U);
					w.number(0U, 2U);
				}
				w.close(all, 2U);
				w.close(whole, 3U);
			}

			[[nodiscard]] auto answer(const bytes message) noexcept -> bool {
				const ca::tls::crypto& crypto = _identity.crypto();
				const auto hello = ca::tls::impl::read_client_hello(message.without_prefix(4U));
				if (!hello)
					return false;
				++_hellos;
				_names_size = hello->_protocols.size();
				ca::copy_bytes(_names, hello->_protocols.data(), _names_size);
				_transcript.add(crypto, message);
				static ca::byte memory[20000];
				ca::tls::impl::byte_writer w{memory};
				if (_options.retries != 0) {
					--_options.retries;
					_transcript.restart(crypto);
					this->put_hello(w, ca::tls::impl::RETRY_RANDOM, *hello, true, _options.retry_group, {});
					_transcript.add(crypto, w.written());
					this->plain(22U, w.written());
					return true;
				}

				ca::tls::impl::byte_reader shares{hello->_shares};
				const ca::u32 group = shares.number(2U);
				const bytes peer = shares.vector(2U);
				ca::byte share[65];
				ca::tls::impl::secret shared;
				const ca::span<ca::byte> own{share, ca::tls::impl::share_size(static_cast<ca::tls::group>(group))};
				if (!crypto.agree(static_cast<ca::tls::group>(group), peer, own, shared._bytes))
					return false;
				ca::byte random[32];
				ca::fill_bytes(random, 5U, sizeof(random));
				this->put_hello(w, random, *hello, false, _options.group != 0U ? _options.group : group, own);
				_transcript.add(crypto, w.written());
				if (_options.joins_hello) {
					w.number(8U, 1U);
					w.number(2U, 3U);
					w.number(0U, 2U);
				}
				this->plain(22U, w.written());
				const ca::byte change[1] = {1U};
				this->plain(20U, change);
				const ca::tls::impl::secret now = _transcript.hash(crypto);
				const ca::tls::impl::secret handshake = ca::tls::impl::handshake_secret(crypto, shared);
				_server = ca::tls::impl::derive_secret(crypto, handshake, "s hs traffic", now);
				_client = ca::tls::impl::derive_secret(crypto, handshake, "c hs traffic", now);
				if (!_writes.set(crypto, _cipher, _server) || !_reads.set(crypto, _cipher, _client))
					return false;
				this->fly(ca::tls::impl::byte_writer{memory});
				const ca::tls::impl::secret master = ca::tls::impl::master_secret(crypto, handshake);
				const ca::tls::impl::secret all = _transcript.hash(crypto);
				_client_traffic = ca::tls::impl::derive_secret(crypto, master, "c ap traffic", all);
				return _writes.set(crypto, _cipher, ca::tls::impl::derive_secret(crypto, master, "s ap traffic", all)).ok();
			}

			/* Everything from EncryptedExtensions to Finished, cut in records of _options.record. */
			auto fly(ca::tls::impl::byte_writer w) noexcept -> void {
				const ca::tls::crypto& crypto = _identity.crypto();
				ca::usz hashed = 0U;
				const auto record = [&](void) noexcept -> void {
					_transcript.add(crypto, w.written().without_prefix(hashed));
					hashed = w.written().size();
				};
				w.number(8U, 1U);
				const ca::usz extensions = w.open(3U);
				const ca::usz list = w.open(2U);
				if (!_options.protocol.empty()) {
					w.number(16U, 2U);
					w.number(static_cast<ca::u32>(_options.protocol.size() + 3U), 2U);
					w.number(static_cast<ca::u32>(_options.protocol.size() + 1U), 2U);
					w.number(static_cast<ca::u32>(_options.protocol.size()), 1U);
					w.bytes(_options.protocol);
				}
				if (_options.extension != 0U) {
					w.number(_options.extension, 2U);
					w.number(0U, 2U);
				}
				w.close(list, 2U);
				w.close(extensions, 3U);
				if (_options.asks) {
					const ca::byte request[15] = {13U, 0U, 0U, 11U, 0U, 0U, 8U, 0U, 13U, 0U, 4U, 0U, 2U, 4U, 3U};
					w.bytes(request);
				}
				if (!_options.skips_certificate) {
					w.bytes(_identity.certificates());
					record();
					ca::byte content[ca::tls::impl::SIGNED_SIZE];
					ca::tls::impl::write_signed_content(_transcript.hash(crypto), content);
					w.number(15U, 1U);
					const ca::usz whole = w.open(3U);
					w.number(_options.scheme != 0U ? _options.scheme : static_cast<ca::u32>(_identity.key()._scheme), 2U);
					const ca::usz signature = w.open(2U);
					if (_options.wrong_signature)
						content[0] ^= 1U;
					w.skip(crypto.sign(_identity.key(), content, ca::span<ca::byte>{w.end(), 512U}).value_or(0U));
					w.close(signature, 2U);
					w.close(whole, 3U);
				}
				record();
				const ca::tls::impl::secret mac = _transcript.finished_mac(crypto, _server);
				w.number(20U, 1U);
				w.number(32U, 3U);
				w.bytes(mac._bytes);
				if (_options.wrong_finished)
					w.end()[-1] ^= 1U;
				record();
				for (bytes left = w.written(); !left.empty(); left = left.without_prefix(_options.record))
					this->sealed(22U, left.prefix(_options.record));
			}
	};

} // namespace tls_test

#endif // ca_tests_tls_server_hpp
