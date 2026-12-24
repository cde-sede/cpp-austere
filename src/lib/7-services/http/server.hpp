#ifndef ca_services_http_server_hpp
#define ca_services_http_server_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "3-system/net/ipv4_endpoint.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "6-resources/io/reactor.hpp"
#include "7-services/http/exchange.hpp"
#include "7-services/http/exchange_end.hpp"
#include "7-services/http/exchange_id.hpp"
#include "7-services/http/impl/context_of.hpp"
#include "7-services/http/impl/default_options.hpp"
#include "7-services/http/impl/server_core.hpp"
#include "7-services/http/impl/service_table.hpp"
#include "7-services/http/is_handler.hpp"
#include "7-services/http/server_options.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- SERVER ---------------------------------------------------------

		/* @DOC Answers HTTP requests on a reactor, building an H (is_handler) for each. HTTP/1.0,
		   1.1 and 2, over TLS when server_options::tls says so; handlers do not see the protocol.

		   make() opens the port, start() begins to accept and pins the server in place: it stays put
		   until cleanup(). One server belongs to one reactor, so to one thread; for several, run one
		   of each per thread with server_options::reuse_port. Memory comes from A: a table of
		   connections at make, one block per connection, with HTTP/2 one more and one per exchange, and what a large respond leaves to send. */
		template <ca::http::is_handler H, ca::is_allocator A = ca::heap>
		class server final : private ca::http::impl::server_core {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::server<H, A>;
				using core = ca::http::impl::server_core;


			public:

				// -- public types -------------------------------------------

				using handler_type   = H;
				using allocator_type = A;

				/* @DOC What handlers are built from: H::context_type, or an empty type. */
				using context_type = ca::http::impl::context_of<H>;

				/* @DOC The same server over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::http::server<H, B>;


			private:

				// -- private members ----------------------------------------

				[[no_unique_address]] context_type _context;
				[[no_unique_address]] A _allocator;


				// -- private lifecycle --------------------------------------

				server(const A& allocator, ca::io::reactor& reactor, const context_type& context, const ca::http::server_options& options) noexcept
				: core{reactor, self::TABLE, options}, _context{context}, _allocator{allocator} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				server(const self&) = delete;

				/* @DOC Takes other's port. Traps once other is started. */
				server(self&& other) noexcept
				: core{ca::move(other)}, _context{other._context}, _allocator{other._allocator} {
				}

				/* @DOC A server listening on endpoint (port 0: one the system picks, see endpoint()), its
				   memory from allocator; connections wait until start(). errc::invalid_argument for
				   limits too small to work with, errc::address_in_use for a port taken. */
				[[nodiscard]] static auto make_in(const A& allocator, ca::io::reactor& reactor, const ca::sys::ipv4_endpoint endpoint, const context_type& context, const ca::http::server_options& options = ca::http::impl::DEFAULT_OPTIONS) noexcept -> ca::result<self> {

					self made{allocator, reactor, context, options};
					const auto opened = made.open(endpoint);
					if (!opened) [[unlikely]]
						return opened.propagate();
					return made;
				}

				/* @DOC make_in over A{}. The context is given when H has a context_type. */
				[[nodiscard]] static auto make(ca::io::reactor& reactor, const ca::sys::ipv4_endpoint endpoint, const context_type& context, const ca::http::server_options& options = ca::http::impl::DEFAULT_OPTIONS) noexcept -> ca::result<self>
				requires ca::is_stateless_allocator<A> && ca::http::impl::has_context<H> {
					return self::make_in(A{}, reactor, endpoint, context, options);
				}

				[[nodiscard]] static auto make(ca::io::reactor& reactor, const ca::sys::ipv4_endpoint endpoint, const ca::http::server_options& options = ca::http::impl::DEFAULT_OPTIONS) noexcept -> ca::result<self>
				requires ca::is_stateless_allocator<A> && (!ca::http::impl::has_context<H>) {
					return self::make_in(A{}, reactor, endpoint, context_type{}, options);
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC Where it listens, the port the system picked included. */
				[[nodiscard]] auto endpoint(void) const noexcept -> ca::result<ca::sys::ipv4_endpoint> {
					return core::endpoint();
				}

				/* @DOC Connections open now. */
				[[nodiscard]] auto connections(void) const noexcept -> ca::u32 {
					return core::connections();
				}

				/* @DOC The exchange called id, or nothing when it has ended: how an answer computed
				   elsewhere finds its way back. On the reactor's thread. */
				[[nodiscard]] auto find(const ca::http::exchange_id id) const noexcept -> ca::optional<ca::http::exchange&> {

					ca::http::exchange* const found = core::find(id);
					if (found == nullptr)
						return ca::nullopt;
					return ca::optional<ca::http::exchange&>{*found};
				}


				// -- methods ------------------------------------------------

				/* @DOC Accepts connections from the reactor's next round on. */
				[[nodiscard]] auto start(void) noexcept -> ca::result<void> {
					return core::start();
				}

				/* @DOC Accepts no more, and ends each connection once its current exchange is answered; the
				   reactor's run returns after the last one when it has nothing else to watch. */
				[[nodiscard]] auto drain(void) noexcept -> ca::result<void> {
					return core::drain();
				}

				/* @DOC Ends every connection at once (exchange_end::stopped) and closes the port. errc::busy,
				   nothing done, from inside a handler's callback: drain() there. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {
					return core::cleanup();
				}


			private:

				// -- private methods ----------------------------------------

				static auto _open(core& server, void* const at) noexcept -> void {

					if constexpr (ca::http::impl::has_context<H>)
						ca::construct_at(static_cast<H*>(at), static_cast<self&>(server)._context);
					else
						ca::construct_at(static_cast<H*>(at));
				}

				[[nodiscard]] static auto _on_request(void* const handler, ca::http::exchange& x) noexcept -> ca::result<void> {
					return static_cast<H*>(handler)->on_request(x);
				}

				[[nodiscard]] static auto _on_body(void* const handler, ca::http::exchange& x, const ca::span<const ca::byte> bytes) noexcept -> ca::result<void> {

					if constexpr (ca::http::impl::has_on_body<H>)
						return static_cast<H*>(handler)->on_body(x, bytes);
					else
						return x.consume(bytes.size());
				}

				[[nodiscard]] static auto _on_body_end(void* const handler, ca::http::exchange& x) noexcept -> ca::result<void> {

					if constexpr (ca::http::impl::has_on_body_end<H>)
						return static_cast<H*>(handler)->on_body_end(x);
					else
						return ca::result<void>{};
				}

				[[nodiscard]] static auto _on_writable(void* const handler, ca::http::exchange& x) noexcept -> ca::result<void> {

					if constexpr (ca::http::impl::has_on_writable<H>)
						return static_cast<H*>(handler)->on_writable(x);
					else
						return ca::result<void>{};
				}

				static auto _on_close(void* const handler, const ca::http::exchange_end why) noexcept -> void {

					if constexpr (ca::http::impl::has_on_close<H>)
						static_cast<H*>(handler)->on_close(why);
					ca::destroy_at(static_cast<H*>(handler));
				}

				[[nodiscard]] static auto _allocate(const core& server, const ca::usz size, const ca::usz alignment) noexcept -> ca::result<ca::allocation> {
					return static_cast<const self&>(server)._allocator.allocate(size, alignment);
				}

				static auto _deallocate(const core& server, const ca::allocation block, const ca::usz alignment) noexcept -> void {
					static_cast<const self&>(server)._allocator.deallocate(block, alignment);
				}


				// -- private constants --------------------------------------

				static constexpr ca::http::impl::service_table TABLE{
					sizeof(H), alignof(H), &self::_open, &self::_on_request, &self::_on_body, &self::_on_body_end, &self::_on_writable, &self::_on_close, &self::_allocate, &self::_deallocate,
				};

		}; // class server

	} // namespace http

} // namespace ca

#endif // ca_services_http_server_hpp
