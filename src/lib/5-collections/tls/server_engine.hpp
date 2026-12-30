#ifndef ca_collections_tls_server_engine_hpp
#define ca_collections_tls_server_engine_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/numeric/min.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "5-collections/tls/identity.hpp"
#include "5-collections/tls/impl/engine_core.hpp"
#include "5-collections/tls/impl/server_handshake.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- SERVER ENGINE --------------------------------------------------

		/* @DOC The server side of a TLS 1.3 connection, without I/O: what the peer sends goes in by
		   receive, or input_window and received; advance opens it; plaintext() is what it said, to be
		   given back with consume. What there is to say goes in by send, and output() is what to
		   write to the peer, told with sent: before the handshake is done too, so after every
		   advance.

		   No early data, resumption or client certificate. A failure of advance is a TLS alert
		   (ca::tls::alert_of), which output() then holds for the peer; the connection is over. */
		template <ca::is_allocator A = ca::heap>
		class server_engine final {


			private:

				// -- private types ------------------------------------------

				using self = ca::tls::server_engine<A>;
				using core = ca::tls::impl::engine_core;


			public:

				// -- public types -------------------------------------------

				using allocator_type = A;

				/* @DOC The same engine over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::tls::server_engine<B>;


			private:

				// -- private members ----------------------------------------

				core* _core;
				[[no_unique_address]] A _allocator;


				// -- private lifecycle --------------------------------------

				server_engine(const A& allocator, core* const made) noexcept
				: _core{made}, _allocator{allocator} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				server_engine(const self&) = delete;

				/* @DOC Takes other's connection, views of it staying valid; other is left over nothing. */
				server_engine(self&& other) noexcept
				: _core{ca::exchange(other._core, nullptr)}, _allocator{other._allocator} {
				}

				/* @DOC An engine for one new connection, its memory from allocator. identity comes from
				   ca::tls::credentials; protocols are the application protocols spoken (ALPN), the
				   preferred first; both outlive the engine. A client that names protocols and none of
				   these is refused. errc::invalid_argument for an identity that holds nothing. */
				[[nodiscard]] static auto make_in(const A& allocator, const ca::tls::identity& identity, const ca::borrowed_slice<const ca::sv::str> protocols = {}) noexcept -> ca::result<self> {

					if (!identity.holds()) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					const auto block = allocator.allocate(sizeof(core) + core::MEMORY, alignof(core));
					if (!block) [[unlikely]]
						return block.propagate();
					core* const made = static_cast<core*>(block->data());
					ca::construct_at(made, static_cast<ca::byte*>(block->data()) + sizeof(core), ca::tls::impl::server_handshake{identity, protocols});
					return self{allocator, made};
				}

				/* @DOC make_in over A{}. */
				[[nodiscard]] static auto make(const ca::tls::identity& identity, const ca::borrowed_slice<const ca::sv::str> protocols = {}) noexcept -> ca::result<self> requires ca::is_stateless_allocator<A> {
					return self::make_in(A{}, identity, protocols);
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC Whether the handshake is done, and send takes bytes. */
				[[nodiscard]] auto is_established(void) const noexcept -> bool {
					return _core->is_established();
				}

				/* @DOC The application protocol agreed on, empty when the client named none. */
				[[nodiscard]] auto protocol(void) const noexcept -> ca::sv::str {
					return _core->protocol();
				}

				/* @DOC Whether the peer said it is done sending. A transport that ends without it may
				   have been cut by someone else. */
				[[nodiscard]] auto peer_closed(void) const noexcept -> bool {
					return _core->peer_closed();
				}

				/* @DOC The bytes to send to the peer. */
				[[nodiscard]] auto output(void) const noexcept -> ca::span<const ca::byte> {
					return _core->output();
				}

				/* @DOC What the peer said, until consumed. */
				[[nodiscard]] auto plaintext(void) const noexcept -> ca::span<const ca::byte> {
					return _core->plaintext();
				}


				// -- input --------------------------------------------------

				/* @DOC Copies as much of bytes as there is room for; returns how many. */
				[[nodiscard]] auto receive(const ca::span<const ca::byte> bytes) noexcept -> ca::usz {

					const ca::span<ca::byte> window = _core->input_window();
					const ca::usz count = ca::min(window.size(), bytes.size());
					ca::copy_bytes(window.data(), bytes.data(), count);
					_core->received(count);
					return count;
				}

				/* @DOC Room to read into; ends the view plaintext() gave. */
				[[nodiscard]] auto input_window(void) noexcept -> ca::span<ca::byte> {
					return _core->input_window();
				}

				/* @DOC count bytes were put at the start of input_window(). */
				auto received(const ca::usz count) noexcept -> void {
					_core->received(count);
				}

				/* @DOC Opens what was received, up to the next plaintext: none after it means more input
				   is needed. */
				[[nodiscard]] auto advance(void) noexcept -> ca::result<void> {
					return _core->advance();
				}

				/* @DOC The first count bytes of plaintext() were taken. */
				auto consume(const ca::usz count) noexcept -> void {
					_core->consume(count);
				}


				// -- output -------------------------------------------------

				/* @DOC Encrypts bytes for the peer, up to the room there is; returns how many. None until
				   is_established(). */
				[[nodiscard]] auto send(const ca::span<const ca::byte> bytes) noexcept -> ca::usz {
					return _core->send(bytes);
				}

				/* @DOC The first count bytes of output() went to the peer. */
				auto sent(const ca::usz count) noexcept -> void {
					_core->sent(count);
				}

				/* @DOC Tells the peer nothing more is sent. */
				auto close(void) noexcept -> void {
					_core->close();
				}


				// -- cleanup ------------------------------------------------

				/* @DOC Forgets the keys and gives the memory back; the engine is over nothing after. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					if (_core == nullptr)
						return ca::result<void>{};
					core* const held = ca::exchange(_core, nullptr);
					held->cleanup();
					ca::destroy_at(held);
					_allocator.deallocate(ca::allocation{held, sizeof(core) + core::MEMORY}, alignof(core));
					return ca::result<void>{};
				}

		}; // class server_engine

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_server_engine_hpp
