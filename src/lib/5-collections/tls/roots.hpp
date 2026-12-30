#ifndef ca_collections_tls_roots_hpp
#define ca_collections_tls_roots_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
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
#include "5-collections/tls/impl/pem.hpp"
#include "5-collections/tls/trust.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- ROOTS ----------------------------------------------------------

		/* @DOC The certificates a client trusts others by, loaded once and shared by every connection
		   through trust(): the system's, one's own, or both. A only holds a certificate while it is
		   read. */
		template <ca::is_allocator A = ca::heap>
		class roots final {


			private:

				// -- private types ------------------------------------------

				using self  = ca::tls::roots<A>;
				using bytes = ca::dynamic_array<ca::byte, A>;


			public:

				// -- public types -------------------------------------------

				using allocator_type = A;

				/* @DOC The same roots over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::tls::roots<B>;


			private:

				// -- private members ----------------------------------------

				ca::tls::crypto _crypto;
				void* _roots;
				[[no_unique_address]] A _allocator;


				// -- private lifecycle --------------------------------------

				roots(const A& allocator, const ca::tls::crypto& crypto, void* const made) noexcept
				: _crypto{crypto}, _roots{made}, _allocator{allocator} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				roots(const self&) = delete;

				roots(self&& other) noexcept
				: _crypto{other._crypto}, _roots{other._roots}, _allocator{other._allocator} {
					other._crypto = ca::tls::crypto{};
				}

				/* @DOC The certificates of a PEM text, and no others: a private authority's, or a server's
				   own when it signed it itself. The memory comes from allocator, the cryptography is
				   crypto's. errc::invalid_argument for a text without any, or with a broken one. */
				[[nodiscard]] static auto make_in(const A& allocator, const ca::tls::crypto& crypto, const ca::sv::str pem) noexcept -> ca::result<self> {

					const auto made = crypto.new_roots(false);
					if (!made) [[unlikely]]
						return made.propagate();
					self held{allocator, crypto, *made};
					const auto added = held.add(pem);
					if (added)
						return held;
					(void)held.cleanup();
					return added.propagate();
				}

				/* @DOC make_in over A{}. */
				[[nodiscard]] static auto make(const ca::tls::crypto& crypto, const ca::sv::str pem) noexcept -> ca::result<self> requires ca::is_stateless_allocator<A> {
					return self::make_in(A{}, crypto, pem);
				}

				/* @DOC The certificates the system trusts, where crypto looks for them. On a system that has
				   none, every server is refused. */
				[[nodiscard]] static auto system_in(const A& allocator, const ca::tls::crypto& crypto) noexcept -> ca::result<self> {

					const auto made = crypto.new_roots(true);
					if (!made) [[unlikely]]
						return made.propagate();
					return self{allocator, crypto, *made};
				}

				/* @DOC system_in over A{}. */
				[[nodiscard]] static auto system(const ca::tls::crypto& crypto) noexcept -> ca::result<self> requires ca::is_stateless_allocator<A> {
					return self::system_in(A{}, crypto);
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC What connections use, valid until cleanup(). */
				[[nodiscard]] auto trust(void) const noexcept -> ca::tls::trust {
					return ca::tls::trust{_crypto, _roots};
				}


				// -- methods ------------------------------------------------

				/* @DOC Trusts the certificates of a PEM text too. Fails as make does; those before a broken
				   one are trusted then. */
				[[nodiscard]] auto add(ca::sv::str pem) noexcept -> ca::result<void> {

					bytes der{_allocator};
					ca::result<void> done = ca::failure{ca::errc::invalid_argument};
					for (;;) {
						const auto block = ca::tls::impl::next_pem(pem);
						if (!block)
							break;
						if (block->_label != ca::sv::str{"CERTIFICATE"})
							continue;
						done = this->_add(der, block->_base64);
						if (!done)
							break;
					}
					(void)der.cleanup();
					return done;
				}


				// -- cleanup ------------------------------------------------

				/* @DOC Gives the certificates back. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					if (_crypto.holds())
						_crypto.free_roots(_roots);
					_crypto = ca::tls::crypto{};
					return ca::result<void>{};
				}


			private:

				// -- private methods ----------------------------------------

				[[nodiscard]] auto _add(bytes& der, const ca::sv::str base64) const noexcept -> ca::result<void> {

					const auto sized = der.resize(base64.size());
					if (!sized) [[unlikely]]
						return sized.propagate();
					const auto size = ca::tls::impl::decode_base64(base64, ca::span<ca::byte>{der.data(), der.size()});
					if (!size)
						return size.propagate();
					return _crypto.add_root(_roots, ca::span<const ca::byte>{der.data(), *size});
				}

		}; // class roots

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_roots_hpp
