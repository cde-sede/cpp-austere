#ifndef ca_services_http_client_hpp
#define ca_services_http_client_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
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
#include "7-services/http/call.hpp"
#include "7-services/http/call_id.hpp"
#include "7-services/http/client_options.hpp"
#include "7-services/http/impl/call_table.hpp"
#include "7-services/http/impl/client_core.hpp"
#include "7-services/http/impl/context_of.hpp"
#include "7-services/http/impl/default_client_options.hpp"
#include "7-services/http/is_call_handler.hpp"
#include "7-services/http/outgoing_request.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- CLIENT ---------------------------------------------------------

		/* @DOC Sends HTTP/1.1 requests from a reactor, building an H (is_call_handler) for each: over
		   TLS when client_options::tls says so, in the clear otherwise; handlers do not see it. To
		   addresses: it resolves no name, and follows no redirect.

		   Connections are kept once their call is over, and carry the next one to the same endpoint,
		   and over TLS the same host; a connection carries one call at a time. When the peer closed a kept one just as a request
		   went out, the request goes out again over a new one, once, if nothing came back and it may
		   be repeated (GET, HEAD, PUT, DELETE, OPTIONS, TRACE, or none of it was sent).

		   One client belongs to one reactor, so to one thread, and stays put from the first start() to
		   cleanup(). Memory comes from A: a table of connections at make, one block per connection, one
		   per call, and what a large body leaves to send. H may still be incomplete where the type is
		   named, so a handler can hold a pointer to its client and start the next call. */
		template <typename H, ca::is_allocator A = ca::heap>
		class client final : private ca::http::impl::client_core {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::client<H, A>;
				using core = ca::http::impl::client_core;


			public:

				// -- public types -------------------------------------------

				using handler_type   = H;
				using allocator_type = A;

				/* @DOC What handlers are built from: H::context_type, or an empty type. */
				using context_type = ca::http::impl::context_of<H>;

				/* @DOC The same client over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::http::client<H, B>;


			private:

				// -- private members ----------------------------------------

				[[no_unique_address]] A _allocator;


				// -- private lifecycle --------------------------------------

				client(const A& allocator, ca::io::reactor& reactor, const ca::http::client_options& options) noexcept
				: core{reactor, self::TABLE, options}, _allocator{allocator} {
					static_assert(ca::http::is_call_handler<H>, "a client's handler has on_response(call&) -> result<void>");
				}


			public:

				// -- public lifecycle ---------------------------------------

				client(const self&) = delete;

				/* @DOC Takes other's memory. Traps once other has a connection. */
				client(self&& other) noexcept
				: core{ca::move(other)}, _allocator{other._allocator} {
				}

				/* @DOC A client without a connection yet, its memory from allocator.
				   errc::invalid_argument for limits too small to work with, or no connection. */
				[[nodiscard]] static auto make_in(const A& allocator, ca::io::reactor& reactor, const ca::http::client_options& options = ca::http::impl::DEFAULT_CLIENT_OPTIONS) noexcept -> ca::result<self> {

					self made{allocator, reactor, options};
					const auto opened = made.open();
					if (!opened) [[unlikely]]
						return opened.propagate();
					return made;
				}

				/* @DOC make_in over A{}. */
				[[nodiscard]] static auto make(ca::io::reactor& reactor, const ca::http::client_options& options = ca::http::impl::DEFAULT_CLIENT_OPTIONS) noexcept -> ca::result<self> requires ca::is_stateless_allocator<A> {
					return self::make_in(A{}, reactor, options);
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC Connections open now, idle ones included. */
				[[nodiscard]] auto connections(void) const noexcept -> ca::u32 {
					return core::connections();
				}

				/* @DOC Calls not over yet. */
				[[nodiscard]] auto calls(void) const noexcept -> ca::u32 {
					return core::calls();
				}

				/* @DOC The call named id, or nothing when it is over. On the reactor's thread. Linear in
				   client_options::max_connections. */
				[[nodiscard]] auto find(const ca::http::call_id id) const noexcept -> ca::optional<ca::http::call&> {

					ca::http::call* const found = core::find(id);
					if (found == nullptr)
						return ca::nullopt;
					return ca::optional<ca::http::call&>{*found};
				}


				// -- methods ------------------------------------------------

				/* @DOC Sends request to endpoint, H built from context, and returns the call's name; its
				   callbacks come from the reactor, never from here. A failure means there is no call, and
				   no handler: errc::invalid_argument for a request that cannot be written, or whose
				   authority names no host a certificate could be for, errc::no_space
				   for a head over the output buffer, errc::busy when max_connections calls are under way
				   (start the next from on_close), errc::not_connected after drain() or cleanup(). */
				[[nodiscard]] auto start(const ca::sys::ipv4_endpoint endpoint, const ca::http::outgoing_request& request, const context_type& context) noexcept -> ca::result<ca::http::call_id> requires ca::http::impl::has_context<H> {
					return core::start(endpoint, request, &context);
				}

				[[nodiscard]] auto start(const ca::sys::ipv4_endpoint endpoint, const ca::http::outgoing_request& request) noexcept -> ca::result<ca::http::call_id> requires (!ca::http::impl::has_context<H>) {
					return core::start(endpoint, request, nullptr);
				}

				/* @DOC Takes no more calls and closes idle connections, now and as calls end: the reactor's
				   run returns after the last one when it has nothing else to watch. */
				auto drain(void) noexcept -> void {
					core::drain();
				}

				/* @DOC Ends every call at once (errc::connection_aborted), closes the connections and gives
				   the memory back. errc::busy, nothing done, from inside a handler's callback. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {
					return core::cleanup();
				}


			private:

				// -- private methods ----------------------------------------

				static auto _open(void* const at, const void* const context) noexcept -> void {

					if constexpr (ca::http::impl::has_context<H>)
						ca::construct_at(static_cast<H*>(at), *static_cast<const context_type*>(context));
					else
						ca::construct_at(static_cast<H*>(at));
				}

				[[nodiscard]] static auto _on_response(void* const handler, ca::http::call& c) noexcept -> ca::result<void> {
					return static_cast<H*>(handler)->on_response(c);
				}

				[[nodiscard]] static auto _on_body(void* const handler, ca::http::call& c, const ca::span<const ca::byte> bytes) noexcept -> ca::result<void> {

					if constexpr (ca::http::impl::has_call_on_body<H>)
						return static_cast<H*>(handler)->on_body(c, bytes);
					else
						return c.consume(bytes.size());
				}

				[[nodiscard]] static auto _on_body_end(void* const handler, ca::http::call& c) noexcept -> ca::result<void> {

					if constexpr (ca::http::impl::has_call_on_body_end<H>)
						return static_cast<H*>(handler)->on_body_end(c);
					else
						return ca::result<void>{};
				}

				[[nodiscard]] static auto _on_writable(void* const handler, ca::http::call& c) noexcept -> ca::result<void> {

					if constexpr (ca::http::impl::has_call_on_writable<H>)
						return static_cast<H*>(handler)->on_writable(c);
					else
						return ca::result<void>{};
				}

				static auto _on_close(void* const handler, const ca::result<void>& done) noexcept -> void {

					if constexpr (ca::http::impl::has_call_on_close<H>)
						static_cast<H*>(handler)->on_close(done);
					ca::destroy_at(static_cast<H*>(handler));
				}

				[[nodiscard]] static auto _allocate(const core& client, const ca::usz size, const ca::usz alignment) noexcept -> ca::result<ca::allocation> {
					return static_cast<const self&>(client)._allocator.allocate(size, alignment);
				}

				static auto _deallocate(const core& client, const ca::allocation block, const ca::usz alignment) noexcept -> void {
					static_cast<const self&>(client)._allocator.deallocate(block, alignment);
				}


				// -- private constants --------------------------------------

				static constexpr ca::http::impl::call_table TABLE{
					sizeof(H), alignof(H), &self::_open, &self::_on_response, &self::_on_body, &self::_on_body_end, &self::_on_writable, &self::_on_close, &self::_allocate, &self::_deallocate,
				};

		}; // class client

	} // namespace http

} // namespace ca

#endif // ca_services_http_client_hpp
