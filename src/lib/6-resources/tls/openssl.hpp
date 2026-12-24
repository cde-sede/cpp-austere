#ifndef ca_resources_tls_openssl_hpp
#define ca_resources_tls_openssl_hpp

#include "2-vocabulary/result.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/foreign_library.hpp"
#include "6-resources/tls/impl/openssl_functions.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- OPENSSL --------------------------------------------------------

		/* @DOC The cryptography of ca::tls done by the host's libcrypto (OpenSSL 3), loaded when made:
		   programs that do not make one do not need it. crypto() borrows it: it must neither move nor
		   be cleaned up while credentials or connections use it.

		   In a program without libc, only the thread that made it may use it (dl::foreign_library). */
		class openssl final {


			private:

				// -- private types ------------------------------------------

				using self = ca::tls::openssl;


				// -- private members ----------------------------------------

				ca::dl::foreign_library _library;
				ca::tls::impl::openssl_functions _functions;


				// -- private lifecycle --------------------------------------

				openssl(ca::dl::foreign_library&& library, const ca::tls::impl::openssl_functions& functions) noexcept;


			public:

				// -- public lifecycle ---------------------------------------

				openssl(const self&) = delete;

				openssl(self&& other) noexcept = default;

				/* @DOC Loads libcrypto.so.3. Fails as dl::foreign_library::make does when there is none;
				   errc::not_supported when it lacks a function. */
				[[nodiscard]] static auto make(void) noexcept -> ca::result<self, ca::report<>>;


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC What ca::tls::credentials::make takes. */
				[[nodiscard]] auto crypto(void) noexcept -> ca::tls::crypto;


				// -- cleanup ------------------------------------------------

				/* @DOC Gives the library back. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void>;

		}; // class openssl

	} // namespace tls

} // namespace ca

#endif // ca_resources_tls_openssl_hpp
