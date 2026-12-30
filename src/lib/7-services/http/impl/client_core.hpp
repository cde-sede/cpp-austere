#ifndef ca_services_http_impl_client_core_hpp
#define ca_services_http_impl_client_core_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/net/ipv4_endpoint.hpp"
#include "6-resources/io/reactor.hpp"
#include "7-services/http/call.hpp"
#include "7-services/http/call_id.hpp"
#include "7-services/http/client_options.hpp"
#include "7-services/http/impl/call_table.hpp"
#include "7-services/http/outgoing_request.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {

	class client_connection;


	// -- CLIENT CORE --------------------------------------------------------

	/* @DOC ca::http::client without its types: the connections, idle or not, and the memory of them
	   and of the calls through the call table. A call has a block of its own, its handler after it, so
	   its connection is free for the next one while on_close runs. */
	class client_core { // final: ignore


		private:

			// -- private types ----------------------------------------------

			using self = ca::http::impl::client_core;


			// -- private constants ------------------------------------------

			static constexpr ca::u32 NO_SLOT = ~ca::u32{0U};


			// -- private members --------------------------------------------

			ca::io::reactor* _reactor;
			const ca::http::impl::call_table* _table;
			ca::http::impl::client_connection** _slots;
			ca::http::client_options _options;
			ca::u64 _serial;
			ca::u32 _connections;
			ca::u32 _calls;
			bool _closed;
			bool _ending;


		protected:

			// -- protected lifecycle ----------------------------------------

			/* @DOC Not live. */
			client_core(ca::io::reactor& reactor, const ca::http::impl::call_table& table, const ca::http::client_options& options) noexcept;

			/* @DOC Takes other's slots. Traps once other has a connection. */
			client_core(self&& other) noexcept;

			/* @DOC Takes the slots, the memory from the table's allocator. */
			[[nodiscard]] auto open(void) noexcept -> ca::result<void>;


		public:

			// -- public lifecycle -------------------------------------------

			client_core(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			[[nodiscard]] auto reactor(void) const noexcept -> ca::io::reactor& {
				return *_reactor;
			}

			[[nodiscard]] auto table(void) const noexcept -> const ca::http::impl::call_table& {
				return *_table;
			}

			[[nodiscard]] auto options(void) const noexcept -> const ca::http::client_options& {
				return _options;
			}

			[[nodiscard]] auto connections(void) const noexcept -> ca::u32 {
				return _connections;
			}

			[[nodiscard]] auto calls(void) const noexcept -> ca::u32 {
				return _calls;
			}

			/* @DOC Whether a connection waits for a next call once its own is over. */
			[[nodiscard]] auto keeps_connections(void) const noexcept -> bool {
				return !_closed && _options.idle_timeout != 0;
			}

			[[nodiscard]] auto find(ca::http::call_id id) const noexcept -> ca::http::call*;

			/* @DOC delay nanoseconds from now on the reactor's clock; never for a negative one. */
			[[nodiscard]] static auto after(ca::i64 delay) noexcept -> ca::i64;


			// -- methods ----------------------------------------------------

			/* @DOC Opens a call, its handler built from what context points to. */
			[[nodiscard]] auto start(ca::sys::ipv4_endpoint endpoint, const ca::http::outgoing_request& request, const void* context) noexcept -> ca::result<ca::http::call_id>;

			auto drain(void) noexcept -> void;

			[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void>;

			/* @DOC Closes a connection that carries no call, and takes its memory and slot back. */
			auto release(ca::http::impl::client_connection& connection) noexcept -> void;

			/* @DOC Tells c's handler, and takes the memory of both back. */
			auto end_call(ca::http::call& c, const ca::result<void>& done) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _connection_to(ca::sys::ipv4_endpoint endpoint, ca::sv::str host, bool& made) noexcept -> ca::result<ca::http::impl::client_connection*>;

			[[nodiscard]] auto _connection_layout(ca::usz& buffers, ca::usz& tls, ca::usz& alignment) const noexcept -> ca::usz;

			[[nodiscard]] auto _call_layout(ca::usz& handler, ca::usz& alignment) const noexcept -> ca::usz;

	}; // class client_core

} // namespace ca::http::impl

#endif // ca_services_http_impl_client_core_hpp
