#ifndef ca_collections_tls_impl_server_handshake_hpp
#define ca_collections_tls_impl_server_handshake_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/cipher.hpp"
#include "5-collections/tls/crypto_state.hpp"
#include "5-collections/tls/group.hpp"
#include "5-collections/tls/identity.hpp"
#include "5-collections/tls/impl/client_hello.hpp"
#include "5-collections/tls/impl/secret.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- SERVER HANDSHAKE ---------------------------------------------------

	/* @DOC The server's side of a TLS 1.3 handshake, in messages: how they travel, in records or in
	   QUIC, is its user's. receive_hello until has_keys(), write_flight, then receive_finished.
	   Messages are whole, their 4-byte header included. Every failure is an alert. */
	class server_handshake final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::server_handshake;

			enum class state : ca::u8 {
				hello,
				second_hello,
				flight,
				finished,
				done,
			};


			// -- private members --------------------------------------------

			ca::tls::identity _identity;
			ca::borrowed_slice<const ca::sv::str> _offered;
			ca::sv::str _protocol;
			ca::tls::sha256_state _transcript;
			ca::tls::impl::secret _handshake;
			ca::tls::impl::secret _client;
			ca::tls::impl::secret _server;
			ca::tls::impl::secret _client_traffic;
			ca::tls::impl::secret _server_traffic;
			ca::tls::cipher _cipher;
			ca::tls::group _group;
			state _state;
			bool _early_data;


		public:

			// -- public constants -------------------------------------------

			/* @DOC The room receive_hello writes in. */
			static constexpr ca::usz HELLO_ROOM = 160U;

			/* @DOC The room write_flight takes beside the certificates. */
			static constexpr ca::usz FLIGHT_ROOM = 1024U;


			// -- public lifecycle -------------------------------------------

			/* @DOC For one connection; protocols are the application protocols spoken, the preferred
			   first, and outlive it. */
			server_handshake(const ca::tls::identity& identity, ca::borrowed_slice<const ca::sv::str> protocols) noexcept;


			// -- accessors --------------------------------------------------

			/* @DOC Whether a hello was agreed to: client() and server() are set, write_flight is next. */
			[[nodiscard]] auto has_keys(void) const noexcept -> bool {
				return _state >= state::flight;
			}

			[[nodiscard]] auto is_done(void) const noexcept -> bool {
				return _state == state::done;
			}

			/* @DOC Whether the client sends early data, which is never accepted: it is to be skipped. */
			[[nodiscard]] auto has_early_data(void) const noexcept -> bool {
				return _early_data;
			}

			[[nodiscard]] auto cipher(void) const noexcept -> ca::tls::cipher {
				return _cipher;
			}

			/* @DOC The application protocol agreed on, empty when the client named none. */
			[[nodiscard]] auto protocol(void) const noexcept -> ca::sv::str {
				return _protocol;
			}

			/* @DOC The secrets of the handshake's keys, then those of the application's, set by
			   write_flight. */
			[[nodiscard]] auto client(void) const noexcept -> const ca::tls::impl::secret& {
				return _client;
			}

			[[nodiscard]] auto server(void) const noexcept -> const ca::tls::impl::secret& {
				return _server;
			}

			[[nodiscard]] auto client_traffic(void) const noexcept -> const ca::tls::impl::secret& {
				return _client_traffic;
			}

			[[nodiscard]] auto server_traffic(void) const noexcept -> const ca::tls::impl::secret& {
				return _server_traffic;
			}


			// -- methods ----------------------------------------------------

			/* @DOC Takes a ClientHello, writes the ServerHello to out, HELLO_ROOM bytes, and returns
			   its size. When has_keys() is false after, it asks for another hello instead. */
			[[nodiscard]] auto receive_hello(ca::span<const ca::byte> message, ca::byte* out) noexcept -> ca::result<ca::usz>;

			/* @DOC Writes the rest of the server's messages, to be sent under server(). */
			[[nodiscard]] auto write_flight(ca::span<ca::byte> out) noexcept -> ca::result<ca::usz>;

			/* @DOC Takes the client's Finished, which ends the handshake. */
			[[nodiscard]] auto receive_finished(ca::span<const ca::byte> message) noexcept -> ca::result<void>;

			/* @DOC Forgets every secret. */
			auto wipe(void) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			auto _record(ca::span<const ca::byte> message) noexcept -> void;

			[[nodiscard]] auto _hash(void) const noexcept -> ca::tls::impl::secret;

			[[nodiscard]] auto _finished_mac(const ca::tls::impl::secret& secret) const noexcept -> ca::tls::impl::secret;

			[[nodiscard]] auto _choose_cipher(const ca::tls::impl::client_hello& hello) noexcept -> ca::result<void>;

			[[nodiscard]] auto _choose_protocol(const ca::tls::impl::client_hello& hello) noexcept -> ca::result<void>;

			[[nodiscard]] auto _choose_share(const ca::tls::impl::client_hello& hello) noexcept -> ca::result<ca::span<const ca::byte>>;

			[[nodiscard]] auto _retry(const ca::tls::impl::client_hello& hello, ca::span<const ca::byte> message, ca::byte* out) noexcept -> ca::usz;

			auto _derive_handshake(const ca::tls::impl::secret& shared) noexcept -> void;

	}; // class server_handshake

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_server_handshake_hpp
