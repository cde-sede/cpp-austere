#ifndef ca_services_http_impl_server_core_hpp
#define ca_services_http_impl_server_core_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/net/ipv4_endpoint.hpp"
#include "5-collections/http/date.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/timer.hpp"
#include "6-resources/io/watcher.hpp"
#include "7-services/http/exchange.hpp"
#include "7-services/http/exchange_id.hpp"
#include "7-services/http/impl/service_table.hpp"
#include "7-services/http/server_options.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {

	class connection;


	// -- CONNECTION SLOT ----------------------------------------------------

	/* @DOC A place for a connection: the one there, or null and the next free place. The serial
	   changes with each connection, so an exchange_id of an earlier one finds nothing. */
	struct connection_slot final {

			using self = ca::http::impl::connection_slot;

			ca::http::impl::connection* _connection;
			ca::u32 _serial;
			ca::u32 _next_free;

	}; // struct connection_slot


	// -- SERVER CORE --------------------------------------------------------

	/* @DOC ca::http::server without its types: the listening socket, the table of connections, and
	   their memory through the service table. Accepting pauses while every slot is taken, and for a
	   moment when the system has no descriptor or memory left. */
	class server_core : public ca::io::watcher<ca::http::impl::server_core>, public ca::io::timer<ca::http::impl::server_core> { // final: ignore


		private:

			// -- private types ----------------------------------------------

			using self = ca::http::impl::server_core;


			// -- private constants ------------------------------------------

			static constexpr ca::u32 NO_SLOT = ~ca::u32{0U};


			// -- private members --------------------------------------------

			ca::io::reactor* _reactor;
			const ca::http::impl::service_table* _table;
			ca::http::impl::connection_slot* _slots;
			ca::http::server_options _options;
			ca::http::date _date;
			ca::i64 _date_seconds;
			int _listener;
			ca::u32 _free_slot;
			ca::u32 _connections;


		protected:

			// -- protected lifecycle ----------------------------------------

			/* @DOC Not live. */
			server_core(ca::io::reactor& reactor, const ca::http::impl::service_table& table, const ca::http::server_options& options) noexcept;

			/* @DOC Takes other's socket and slots. Traps once other is started. */
			server_core(self&& other) noexcept;

			/* @DOC Opens the socket and takes the slots, the memory from the table's allocator. */
			[[nodiscard]] auto open(ca::sys::ipv4_endpoint endpoint) noexcept -> ca::result<void>;


		public:

			// -- public lifecycle -------------------------------------------

			server_core(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			[[nodiscard]] auto reactor(void) const noexcept -> ca::io::reactor& {
				return *_reactor;
			}

			[[nodiscard]] auto table(void) const noexcept -> const ca::http::impl::service_table& {
				return *_table;
			}

			[[nodiscard]] auto options(void) const noexcept -> const ca::http::server_options& {
				return _options;
			}

			[[nodiscard]] auto connections(void) const noexcept -> ca::u32 {
				return _connections;
			}

			[[nodiscard]] auto endpoint(void) const noexcept -> ca::result<ca::sys::ipv4_endpoint>;

			/* @DOC The current time as a date field, written once per second. */
			[[nodiscard]] auto date_text(void) noexcept -> ca::sv::str;

			[[nodiscard]] auto find(ca::http::exchange_id id) const noexcept -> ca::http::exchange*;


			// -- methods ----------------------------------------------------

			[[nodiscard]] auto start(void) noexcept -> ca::result<void>;

			[[nodiscard]] auto drain(void) noexcept -> ca::result<void>;

			[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void>;

			auto on_readable(ca::io::reactor& r) noexcept -> void;

			auto on_timer(ca::io::reactor& r) noexcept -> void;

			/* @DOC Takes back the slot and the memory of a connection that ended. */
			auto release(ca::http::impl::connection& connection) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _welcome(int fd) noexcept -> bool;

			auto _pause(void) noexcept -> void;

			[[nodiscard]] auto _layout(ca::usz& handler, ca::usz& buffers, ca::usz& tls, ca::usz& alignment) const noexcept -> ca::usz;

	}; // class server_core

} // namespace ca::http::impl

#endif // ca_services_http_impl_server_core_hpp
