#ifndef ca_collections_tls_credentials_hpp
#define ca_collections_tls_credentials_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/identity.hpp"
#include "5-collections/tls/impl/pem.hpp"
#include "5-collections/tls/private_key.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- CREDENTIALS ----------------------------------------------------

		/* @DOC The certificates and the private key of a server, loaded once and shared by every
		   connection through identity(). */
		template <ca::is_allocator A = ca::heap>
		class credentials final {


			private:

				// -- private types ------------------------------------------

				using self  = ca::tls::credentials<A>;
				using bytes = ca::dynamic_array<ca::byte, A>;


			public:

				// -- public types -------------------------------------------

				using allocator_type = A;

				/* @DOC The same credentials over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::tls::credentials<B>;


			private:

				// -- private constants --------------------------------------

				static constexpr ca::usz HEADER = 8U;
				static constexpr ca::usz MAX_MESSAGE = 14000U;


				// -- private members ----------------------------------------

				ca::tls::crypto _crypto;
				ca::tls::private_key _key;
				bytes _message;


				// -- private lifecycle --------------------------------------

				credentials(const ca::tls::crypto& crypto, const ca::tls::private_key& key, bytes&& message) noexcept
				: _crypto{crypto}, _key{key}, _message{ca::move(message)} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				credentials(const self&) = delete;

				credentials(self&& other) noexcept
				: _crypto{other._crypto}, _key{other._key}, _message{ca::move(other._message)} {
					other._crypto = ca::tls::crypto{};
				}

				/* @DOC From PEM texts, as certificate tools write them: chain, the server's certificate
				   first, then those between it and a root; key, its private key (P-256, RSA or Ed25519),
				   not encrypted. The memory comes from allocator, the cryptography is crypto's.
				   errc::invalid_argument for a text that is not that, errc::no_space for a chain over
				   14000 bytes. That the key is the certificate's is not checked: clients would refuse. */
				[[nodiscard]] static auto make_in(const A& allocator, const ca::tls::crypto& crypto, const ca::sv::str chain, const ca::sv::str key) noexcept -> ca::result<self> {

					auto loaded = self::_load_key(allocator, crypto, key);
					if (!loaded)
						return loaded.propagate();
					bytes message{allocator};
					const auto read = self::_read_chain(message, chain);
					if (!read) {
						crypto.free_key(*loaded);
						(void)message.cleanup();
						return read.propagate();
					}
					return self{crypto, *loaded, ca::move(message)};
				}

				/* @DOC make_in over A{}. */
				[[nodiscard]] static auto make(const ca::tls::crypto& crypto, const ca::sv::str chain, const ca::sv::str key) noexcept -> ca::result<self> requires ca::is_stateless_allocator<A> {
					return self::make_in(A{}, crypto, chain, key);
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC What connections use, valid until cleanup(). */
				[[nodiscard]] auto identity(void) const noexcept -> ca::tls::identity {
					return ca::tls::identity{_crypto, _key, ca::span<const ca::byte>{_message.data(), _message.size()}};
				}


				// -- cleanup ------------------------------------------------

				/* @DOC Forgets the key and gives the memory back. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					if (_crypto.holds())
						_crypto.free_key(_key);
					_crypto = ca::tls::crypto{};
					return _message.cleanup();
				}


			private:

				// -- private methods ----------------------------------------

				[[nodiscard]] static auto _load_key(const A& allocator, const ca::tls::crypto& crypto, ca::sv::str text) noexcept -> ca::result<ca::tls::private_key> {
					for (;;) {
						const auto block = ca::tls::impl::next_pem(text);
						if (!block)
							return ca::failure{ca::errc::invalid_argument};
						if (!block->_label.ends_with("PRIVATE KEY"))
							continue;
						bytes der{allocator};
						const auto sized = der.resize(block->_base64.size());
						if (!sized)
							return sized.propagate();
						const auto size = ca::tls::impl::decode_base64(block->_base64, ca::span<ca::byte>{der.data(), der.size()});
						ca::result<ca::tls::private_key> key = ca::failure{ca::errc::invalid_argument};
						if (size)
							key = crypto.load_key(ca::span<const ca::byte>{der.data(), *size});
						ca::wipe_bytes(der.data(), der.size());
						(void)der.cleanup();
						return key;
					}
				}

				static auto _put_size(ca::byte* const at, const ca::usz size) noexcept -> void {

					at[0] = static_cast<ca::byte>(size >> 16U);
					at[1] = static_cast<ca::byte>(size >> 8U);
					at[2] = static_cast<ca::byte>(size);
				}

				/* The Certificate message: type, size, an empty context, then each certificate with its
				   size and no extension. */
				[[nodiscard]] static auto _read_chain(bytes& message, ca::sv::str text) noexcept -> ca::result<void> {

					const auto headed = message.resize(HEADER);
					if (!headed)
						return headed.propagate();
					for (;;) {
						const auto block = ca::tls::impl::next_pem(text);
						if (!block)
							break;
						if (block->_label != ca::sv::str{"CERTIFICATE"})
							continue;
						const ca::usz at = message.size();
						const auto sized = message.resize(at + 3U + block->_base64.size());
						if (!sized)
							return sized.propagate();
						const auto size = ca::tls::impl::decode_base64(block->_base64, ca::span<ca::byte>{message.data() + at + 3U, block->_base64.size()});
						if (!size)
							return size.propagate();
						self::_put_size(message.data() + at, *size);
						message[at + 3U + *size] = 0U;
						message[at + 4U + *size] = 0U;
						const auto cut = message.resize(at + 5U + *size);
						if (!cut)
							return cut.propagate();
					}
					if (message.size() == HEADER)
						return ca::failure{ca::errc::invalid_argument};
					if (message.size() > MAX_MESSAGE)
						return ca::failure{ca::errc::no_space};
					message[0U] = 11U;
					self::_put_size(message.data() + 1U, message.size() - 4U);
					message[4U] = 0U;
					self::_put_size(message.data() + 5U, message.size() - HEADER);
					return ca::result<void>{};
				}

		}; // class credentials

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_credentials_hpp
