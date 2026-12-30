#ifndef ca_services_http_impl_client_tls_hpp
#define ca_services_http_impl_client_tls_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/impl/engine_core.hpp"
#include "5-collections/tls/impl/server_name.hpp"
#include "5-collections/tls/trust.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- CLIENT TLS ---------------------------------------------------------

	/* @DOC The TLS side of a client's connection: the host the server is to prove it is, and an
	   engine, begun anew for each socket. Stays where it is made. */
	class client_tls final {


		private:

			// -- private types ----------------------------------------------

			using self        = ca::http::impl::client_tls;
			using engine_type = ca::tls::impl::client_engine_core;


			// -- private members --------------------------------------------

			ca::tls::trust _trust;
			ca::usz _host_size;
			bool _open;
			char _host[ca::tls::impl::MAX_NAME];
			alignas(engine_type) ca::byte _engine[sizeof(engine_type)];
			ca::byte _memory[engine_type::MEMORY];


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC For connections to host, an is_server_name, copied; no engine yet. */
			client_tls(const ca::tls::trust& trust, ca::sv::str host) noexcept;

			client_tls(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			[[nodiscard]] auto host(void) const noexcept -> ca::sv::str {
				return ca::sv::str{_host, _host_size};
			}

			/* @DOC Whether there is an engine. */
			[[nodiscard]] auto is_open(void) const noexcept -> bool {
				return _open;
			}

			[[nodiscard]] auto engine(void) noexcept -> engine_type&;

			[[nodiscard]] auto engine(void) const noexcept -> const engine_type&;


			// -- methods ----------------------------------------------------

			/* @DOC Begins a handshake, on a new engine. */
			[[nodiscard]] auto open(void) noexcept -> ca::result<void>;

			/* @DOC Forgets the engine and its keys. */
			auto close(void) noexcept -> void;

	}; // class client_tls

} // namespace ca::http::impl

#endif // ca_services_http_impl_client_tls_hpp
