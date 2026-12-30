// A TLS 1.3 client just able to try ca::tls::server_engine, for tests and fuzzing. Its keys come
// from ca's own key schedule (checked against RFC 8448 by tls_key_schedule), and both sides share a
// fixed secret: the crypto it hands out is the real one but for the key agreement.
#ifndef ca_tests_tls_client_hpp
#define ca_tests_tls_client_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/impl/byte_reader.hpp"
#include "5-collections/tls/impl/byte_writer.hpp"
#include "5-collections/tls/impl/key_schedule.hpp"
#include "5-collections/tls/impl/record_keys.hpp"

namespace tls_test {

	/* A self-signed P-256 certificate for localhost, made for these tests, and its key. */
	inline constexpr char CERTIFICATE[] = R"(
-----BEGIN CERTIFICATE-----
MIIBkjCCATmgAwIBAgIUJzkW5f2PLSs6EgOFSr7Es2ixtSYwCgYIKoZIzj0EAwIw
FDESMBAGA1UEAwwJbG9jYWxob3N0MB4XDTI2MTIyMzIyMDExOVoXDTI3MDEyMjIy
MDExOVowFDESMBAGA1UEAwwJbG9jYWxob3N0MFkwEwYHKoZIzj0CAQYIKoZIzj0D
AQcDQgAEmYgjggv70O7FXfJedGldUTp/wpTvVEKGV2Auwycn09FGQg+BR7z9XbxC
BvGF/mEKY6/yDYOVmm0EcBPKMBbDO6NpMGcwHQYDVR0OBBYEFIXQAvwSmkJy3qRr
BnkXyFB97bm8MB8GA1UdIwQYMBaAFIXQAvwSmkJy3qRrBnkXyFB97bm8MA8GA1Ud
EwEB/wQFMAMBAf8wFAYDVR0RBA0wC4IJbG9jYWxob3N0MAoGCCqGSM49BAMCA0cA
MEQCIHJke7uXDxeQLmYRoFqGlxCUyG0cPBQAuKbXP1Kuth5YAiA8wBFmaX0pNPCQ
jtJLyeBUF7uG0zdGrmhqQHUFg4/vkA==
-----END CERTIFICATE-----
)";

	inline constexpr char KEY[] = R"(
-----BEGIN PRIVATE KEY-----
MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgr4PY61btlZIwQ3OY
6Ozv/aDmlIN4wexuMSyg/rCuelShRANCAASZiCOCC/vQ7sVd8l50aV1ROn/ClO9U
QoZXYC7DJyfT0UZCD4FHvP1dvEIG8YX+YQpjr/INg5WabQRwE8owFsM7
-----END PRIVATE KEY-----
)";

	/* real, but every key agreement gives the secret 42 42 42... */
	struct shared_crypto final {
			ca::tls::crypto real;

			static auto of(void* const p) noexcept -> const ca::tls::crypto& {
				return static_cast<shared_crypto*>(p)->real;
			}

			static constexpr ca::tls::crypto_table TABLE{
				[](void* p, ca::tls::sha256_state& s) noexcept -> void { of(p).sha256_begin(s); },
				[](void* p, ca::tls::sha256_state& s, ca::span<const ca::byte> b) noexcept -> void { of(p).sha256_add(s, b); },
				[](void* p, ca::tls::sha256_state& s, ca::span<ca::byte> d) noexcept -> void { of(p).sha256_end(s, d); },
				[](void* p, ca::tls::aead_state& s, ca::tls::cipher c, ca::span<const ca::byte> k) noexcept -> ca::result<void> { return of(p).aead_begin(s, c, k); },
				[](void* p, ca::tls::aead_state& s) noexcept -> void { of(p).aead_end(s); },
				[](void* p, ca::tls::aead_state& s, ca::span<const ca::byte> n, ca::span<const ca::byte> h, ca::span<ca::byte> t, ca::span<ca::byte> g) noexcept -> ca::result<void> { return of(p).seal(s, n, h, t, g); },
				[](void* p, ca::tls::aead_state& s, ca::span<const ca::byte> n, ca::span<const ca::byte> h, ca::span<ca::byte> t, ca::span<const ca::byte> g) noexcept -> ca::result<void> { return of(p).open(s, n, h, t, g); },
				[](void*, ca::tls::group, ca::span<const ca::byte>, ca::span<ca::byte> share, ca::span<ca::byte> secret) noexcept -> ca::result<void> {
					ca::fill_bytes(share.data(), 9U, share.size());
					ca::fill_bytes(secret.data(), 0x42U, secret.size());
					return {};
				},
				[](void* p, ca::span<const ca::byte> d) noexcept -> ca::result<ca::tls::private_key> { return of(p).load_key(d); },
				[](void* p, void* h) noexcept -> void { of(p).free_key(ca::tls::private_key{h, ca::tls::signature_scheme::ed25519}); },
				[](void* p, const ca::tls::private_key& k, ca::span<const ca::byte> c, ca::span<ca::byte> s) noexcept -> ca::result<ca::usz> { return of(p).sign(k, c, s); },
				[](void*, ca::tls::group, ca::span<ca::byte> share) noexcept -> ca::result<void*> {
					ca::fill_bytes(share.data(), 9U, share.size());
					return nullptr;
				},
				[](void*, void*, ca::tls::group, ca::span<const ca::byte>, ca::span<ca::byte> secret) noexcept -> ca::result<void> {
					ca::fill_bytes(secret.data(), 0x42U, secret.size());
					return {};
				},
				[](void* p, bool s) noexcept -> ca::result<void*> { return of(p).new_roots(s); },
				[](void* p, void* r, ca::span<const ca::byte> d) noexcept -> ca::result<void> { return of(p).add_root(r, d); },
				[](void* p, void* r) noexcept -> void { of(p).free_roots(r); },
				[](void* p, void* r, ca::borrowed_slice<const ca::span<const ca::byte>> c, ca::sv::str n) noexcept -> ca::result<void*, ca::tls::alert> { return of(p).verify_chain(r, c, n); },
				[](void* p, void* k, ca::tls::signature_scheme a, ca::span<const ca::byte> c, ca::span<const ca::byte> s) noexcept -> ca::result<void> { return of(p).verify(k, a, c, s); },
			};

			auto crypto(void) noexcept -> ca::tls::crypto {
				return ca::tls::crypto{TABLE, this};
			}
	};

	struct hello_options final {
			ca::u32 cipher{0x1301U};
			ca::u32 share{29U};
			ca::u32 version{0x0304U};
			ca::u32 scheme{0x0403U};
			ca::sv::str protocol{};
			bool early_data{false};
	};

	class client final {

		public:

			ca::tls::crypto _crypto;
			ca::tls::sha256_state _transcript{};
			ca::tls::impl::record_keys _reads{};
			ca::tls::impl::record_keys _writes{};
			ca::tls::impl::secret _handshake{};
			ca::tls::impl::secret _client{};
			ca::tls::impl::secret _server{};
			ca::tls::impl::secret _client_traffic{};
			ca::tls::cipher _cipher{};
			ca::byte _messages[20000];
			ca::usz _size{0U};
			ca::byte _text[40000];
			ca::usz _text_size{0U};
			ca::byte _record[17000];
			int _alert{-1};
			int _updates{0};
			bool _retry{false};
			bool _flown{false};

			explicit client(const ca::tls::crypto& crypto) noexcept
			: _crypto{crypto} {
				_crypto.sha256_begin(_transcript);
			}

			auto cleanup(void) noexcept -> void {
				_reads.wipe(_crypto);
				_writes.wipe(_crypto);
			}

			[[nodiscard]] auto text(void) const noexcept -> ca::sv::str {
				return ca::sv::str{reinterpret_cast<const char*>(_text), _text_size};
			}

			[[nodiscard]] auto hash(void) const noexcept -> ca::tls::impl::secret {
				ca::tls::sha256_state state = _transcript;
				ca::tls::impl::secret digest;
				_crypto.sha256_end(state, digest._bytes);
				return digest;
			}

			/* A plain record, valid until the next. */
			auto plain(const ca::byte type, const ca::span<const ca::byte> content) noexcept -> ca::span<const ca::byte> {
				ca::tls::impl::byte_writer w{_record};
				w.number(type, 1U);
				w.number(0x0303U, 2U);
				w.number(static_cast<ca::u32>(content.size()), 2U);
				w.bytes(content);
				return w.written();
			}

			/* An encrypted one, padding zeros at its end. */
			auto sealed(const ca::byte type, const ca::span<const ca::byte> content, const ca::usz padding = 0U) noexcept -> ca::span<const ca::byte> {
				ca::tls::impl::byte_writer w{_record};
				w.number(23U, 1U);
				w.number(0x0303U, 2U);
				w.number(static_cast<ca::u32>(content.size() + 1U + padding + 16U), 2U);
				w.bytes(content);
				w.number(type, 1U);
				ca::fill_bytes(w.end(), 0U, padding);
				w.skip(padding);
				const ca::usz size = content.size() + 1U + padding;
				if (!_writes.seal(_crypto, ca::span<const ca::byte>{_record, 5U}, ca::span<ca::byte>{_record + 5U, size}, ca::span<ca::byte>{w.end(), 16U}))
					return {};
				w.skip(16U);
				return w.written();
			}

			auto hello(const hello_options& o) noexcept -> ca::span<const ca::byte> {
				ca::byte message[512];
				ca::tls::impl::byte_writer w{message};
				w.number(1U, 1U);
				const ca::usz whole = w.open(3U);
				w.number(0x0303U, 2U);
				ca::fill_bytes(w.end(), 7U, 32U);
				w.skip(32U);
				w.number(32U, 1U);
				ca::fill_bytes(w.end(), 8U, 32U);
				w.skip(32U);
				w.number(4U, 2U);
				w.number(0x1302U, 2U);
				w.number(o.cipher, 2U);
				w.number(0x0100U, 2U);
				const ca::usz all = w.open(2U);
				w.number(43U, 2U);
				w.number(3U, 2U);
				w.number(2U, 1U);
				w.number(o.version, 2U);
				w.number(10U, 2U);
				w.number(6U, 2U);
				w.number(4U, 2U);
				w.number(29U, 2U);
				w.number(23U, 2U);
				w.number(13U, 2U);
				w.number(4U, 2U);
				w.number(2U, 2U);
				w.number(o.scheme, 2U);
				w.number(51U, 2U);
				const ca::usz extension = w.open(2U);
				const ca::usz shares = w.open(2U);
				if (o.share != 0U) {
					const ca::usz size = o.share == 29U ? 32U : 65U;
					w.number(o.share, 2U);
					w.number(static_cast<ca::u32>(size), 2U);
					ca::fill_bytes(w.end(), 4U, size);
					w.skip(size);
				}
				w.close(shares, 2U);
				w.close(extension, 2U);
				if (!o.protocol.empty()) {
					w.number(16U, 2U);
					w.number(static_cast<ca::u32>(o.protocol.size() + 3U), 2U);
					w.number(static_cast<ca::u32>(o.protocol.size() + 1U), 2U);
					w.number(static_cast<ca::u32>(o.protocol.size()), 1U);
					w.bytes(o.protocol);
				}
				if (o.early_data) {
					w.number(42U, 2U);
					w.number(0U, 2U);
				}
				w.close(all, 2U);
				w.close(whole, 3U);
				_crypto.sha256_add(_transcript, w.written());
				return this->plain(22U, w.written());
			}

			auto finished(void) noexcept -> ca::span<const ca::byte> {
				ca::byte message[36] = {20U, 0U, 0U, 32U};
				const ca::tls::impl::secret mac = this->mac(_client);
				ca::copy_bytes(message + 4U, mac._bytes, 32U);
				const ca::span<const ca::byte> record = this->sealed(22U, message);
				(void)_writes.set(_crypto, _cipher, _client_traffic);
				return record;
			}

			[[nodiscard]] auto mac(const ca::tls::impl::secret& from) const noexcept -> ca::tls::impl::secret {
				ca::tls::impl::secret key;
				ca::tls::impl::expand_label(_crypto, from, "finished", {}, key._bytes);
				const ca::tls::impl::secret h = this->hash();
				return ca::tls::impl::hmac(_crypto, key._bytes, h._bytes);
			}

			/* Takes whole records of the server; false for one that is wrong. */
			[[nodiscard]] auto take(const ca::span<const ca::byte> records) noexcept -> bool {
				ca::tls::impl::byte_reader r{records};
				while (!r.empty()) {
					ca::byte header[5];
					const ca::span<const ca::byte> h = r.take(5U);
					if (h.size() != 5U)
						return false;
					ca::copy_bytes(header, h.data(), 5U);
					const ca::span<const ca::byte> body = r.take(static_cast<ca::usz>(header[3]) << 8U | header[4]);
					if (!r.is_whole() || body.empty())
						return false;
					if (header[0] == 20U)
						continue;
					ca::byte text[17000];
					ca::copy_bytes(text, body.data(), body.size());
					ca::usz size = body.size();
					ca::byte type = header[0];
					if (type == 23U) {
						size -= 16U;
						if (!_reads.open(_crypto, header, ca::span<ca::byte>{text, size}, body.without_prefix(size)))
							return false;
						type = text[--size];
					}
					if (type == 21U)
						_alert = text[1];
					else if (type == 23U) {
						ca::copy_bytes(_text + _text_size, text, size);
						_text_size += size;
					}
					else {
						ca::copy_bytes(_messages + _size, text, size);
						_size += size;
						if (!this->read_messages())
							return false;
					}
				}
				return true;
			}

			[[nodiscard]] auto read_messages(void) noexcept -> bool {
				ca::usz at = 0U;
				while (_size - at >= 4U) {
					const ca::byte* const m = _messages + at;
					const ca::usz size = 4U + (static_cast<ca::usz>(m[1]) << 16U | static_cast<ca::usz>(m[2]) << 8U | m[3]);
					if (_size - at < size)
						break;
					if (!this->read_message(ca::span<const ca::byte>{m, size}))
						return false;
					at += size;
				}
				_size = _size == at ? 0U : _size;
				return true;
			}

			[[nodiscard]] auto read_message(const ca::span<const ca::byte> m) noexcept -> bool {
				if (m[0U] == 24U) {
					++_updates;
					return _reads.update(_crypto).ok();
				}
				if (m[0U] == 20U) {
					const ca::tls::impl::secret expected = this->mac(_server);
					if (!ca::tls::impl::same_secret(expected, m.without_prefix(4U)))
						return false;
				}
				if (m[0U] == 2U && m[6U] == 0xCFU && m[7U] == 0x21U && m[8U] == 0xADU && m[9U] == 0x74U) {
					const ca::tls::impl::secret first = this->hash();
					const ca::byte header[4] = {254U, 0U, 0U, 32U};
					_crypto.sha256_begin(_transcript);
					_crypto.sha256_add(_transcript, header);
					_crypto.sha256_add(_transcript, first._bytes);
					_crypto.sha256_add(_transcript, m);
					_retry = true;
					return true;
				}
				_crypto.sha256_add(_transcript, m);
				if (m[0U] == 2U) {
					_cipher = static_cast<ca::tls::cipher>(m[71U] << 8U | m[72U]);
					ca::byte secret[32];
					const ca::byte zeros[32] = {};
					ca::fill_bytes(secret, 0x42U, 32U);
					const ca::tls::impl::secret none = ca::tls::impl::empty_hash(_crypto);
					const ca::tls::impl::secret early = ca::tls::impl::hmac(_crypto, zeros, zeros);
					const ca::tls::impl::secret salt = ca::tls::impl::derive_secret(_crypto, early, "derived", none);
					const ca::tls::impl::secret now = this->hash();
					_handshake = ca::tls::impl::hmac(_crypto, salt._bytes, secret);
					_client = ca::tls::impl::derive_secret(_crypto, _handshake, "c hs traffic", now);
					_server = ca::tls::impl::derive_secret(_crypto, _handshake, "s hs traffic", now);
					return _reads.set(_crypto, _cipher, _server) && _writes.set(_crypto, _cipher, _client);
				}
				if (m[0U] == 20U) {
					const ca::byte zeros[32] = {};
					const ca::tls::impl::secret none = ca::tls::impl::empty_hash(_crypto);
					const ca::tls::impl::secret salt = ca::tls::impl::derive_secret(_crypto, _handshake, "derived", none);
					const ca::tls::impl::secret master = ca::tls::impl::hmac(_crypto, salt._bytes, zeros);
					const ca::tls::impl::secret now = this->hash();
					_client_traffic = ca::tls::impl::derive_secret(_crypto, master, "c ap traffic", now);
					_flown = true;
					return _reads.set(_crypto, _cipher, ca::tls::impl::derive_secret(_crypto, master, "s ap traffic", now)).ok();
				}
				return true;
			}
	};

} // namespace tls_test

#endif // ca_tests_tls_client_hpp
