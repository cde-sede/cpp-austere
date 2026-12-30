#ifndef ca_collections_tls_impl_client_handshake_hpp
#define ca_collections_tls_impl_client_handshake_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/cipher.hpp"
#include "5-collections/tls/group.hpp"
#include "5-collections/tls/impl/handshake_message.hpp"
#include "5-collections/tls/impl/secret.hpp"
#include "5-collections/tls/impl/server_hello.hpp"
#include "5-collections/tls/impl/transcript.hpp"
#include "5-collections/tls/trust.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- CLIENT HANDSHAKE ---------------------------------------------------

	/* @DOC The client's side of a TLS 1.3 handshake, in messages, as server_handshake is the
	   server's: write_hello, receive_hello until has_keys(), receive until owes_flight(), then
	   write_flight. Messages are whole, their 4-byte header included. Every failure is an alert.

	   The server is judged as soon as its certificates come, and nothing is said past the hellos
	   before it proved it has the key of the first. */
	class client_handshake final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::client_handshake;

			enum class state : ca::u8 {
				start,
				hello,
				second_hello,
				extensions,
				request_or_certificate,
				certificate,
				verify,
				finished,
				flight,
				done,
			};


			// -- private members --------------------------------------------

			ca::tls::trust _trust;
			ca::sv::str _name;
			ca::borrowed_slice<const ca::sv::str> _offered;
			ca::sv::str _protocol;
			ca::tls::impl::transcript _transcript;
			ca::tls::impl::secret _handshake;
			ca::tls::impl::secret _client;
			ca::tls::impl::secret _server;
			ca::tls::impl::secret _client_traffic;
			ca::tls::impl::secret _server_traffic;
			ca::byte _random[32];
			ca::byte _session[32];
			ca::byte _share[ca::tls::impl::MAX_SHARE];
			void* _own_key;
			void* _server_key;
			ca::tls::cipher _cipher;
			ca::tls::group _group;
			state _state;
			bool _asked;


		public:

			// -- public constants -------------------------------------------

			/* @DOC Which side it is. */
			static constexpr bool IS_CLIENT = true;

			/* @DOC The size of the longest list of application protocols, each with one byte more. */
			static constexpr ca::usz MAX_PROTOCOLS = 512U;

			/* @DOC The size of the longest cookie given back to a server. */
			static constexpr ca::usz MAX_COOKIE = 4096U;

			/* @DOC The room write_hello and receive_hello write in. */
			static constexpr ca::usz HELLO_ROOM = 1024U + 6U + MAX_COOKIE;

			/* @DOC The room write_flight writes in. */
			static constexpr ca::usz FLIGHT_ROOM = 64U;


			// -- public lifecycle -------------------------------------------

			/* @DOC For one connection to the server called name, an is_server_name; protocols are the
			   application protocols offered, the preferred first, MAX_PROTOCOLS bytes at most. trust,
			   name and protocols outlive it. */
			client_handshake(const ca::tls::trust& trust, ca::sv::str name, ca::borrowed_slice<const ca::sv::str> protocols) noexcept;


			// -- accessors --------------------------------------------------

			[[nodiscard]] auto crypto(void) const noexcept -> const ca::tls::crypto& {
				return _trust.crypto();
			}

			/* @DOC Whether a server's hello was agreed to: client() and server() are set. */
			[[nodiscard]] auto has_keys(void) const noexcept -> bool {
				return _state >= state::extensions;
			}

			/* @DOC Whether the server is done, and was found good: write_flight is next. */
			[[nodiscard]] auto owes_flight(void) const noexcept -> bool {
				return _state == state::flight;
			}

			[[nodiscard]] auto cipher(void) const noexcept -> ca::tls::cipher {
				return _cipher;
			}

			/* @DOC The application protocol the server chose, empty when it named none. */
			[[nodiscard]] auto protocol(void) const noexcept -> ca::sv::str {
				return _protocol;
			}

			/* @DOC The secrets of the handshake's keys, then those of the application's, set once
			   owes_flight(). */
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

			/* @DOC Writes the ClientHello to out, HELLO_ROOM bytes, and returns its size. */
			[[nodiscard]] auto write_hello(ca::byte* out) noexcept -> ca::result<ca::usz>;

			/* @DOC Takes a ServerHello. When it asks for another hello, writes that to out, HELLO_ROOM
			   bytes, and returns its size; otherwise 0, and has_keys(). */
			[[nodiscard]] auto receive_hello(ca::span<const ca::byte> message, ca::byte* out) noexcept -> ca::result<ca::usz>;

			/* @DOC Takes the server's next message, sent under server(). */
			[[nodiscard]] auto receive(ca::span<const ca::byte> message) noexcept -> ca::result<void>;

			/* @DOC Writes the last messages to out, FLIGHT_ROOM bytes, to be sent under client(). */
			[[nodiscard]] auto write_flight(ca::byte* out) noexcept -> ca::usz;

			/* @DOC Forgets every secret, and gives the keys back. */
			auto wipe(void) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _put_hello(ca::byte* out, ca::span<const ca::byte> cookie) noexcept -> ca::result<ca::usz>;

			[[nodiscard]] auto _retry(const ca::tls::impl::server_hello& hello, ca::span<const ca::byte> message, ca::byte* out) noexcept -> ca::result<ca::usz>;

			[[nodiscard]] auto _read_extensions(ca::span<const ca::byte> body) noexcept -> ca::result<void>;

			[[nodiscard]] auto _take_protocol(ca::span<const ca::byte> list) noexcept -> ca::result<void>;

			[[nodiscard]] auto _judge(ca::span<const ca::byte> body) noexcept -> ca::result<void>;

			[[nodiscard]] auto _check_signature(ca::span<const ca::byte> body) noexcept -> ca::result<void>;

	}; // class client_handshake

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_client_handshake_hpp
