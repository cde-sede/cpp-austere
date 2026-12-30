#ifndef ca_collections_tls_impl_engine_core_hpp
#define ca_collections_tls_impl_engine_core_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/impl/client_handshake.hpp"
#include "5-collections/tls/impl/record_keys.hpp"
#include "5-collections/tls/impl/server_handshake.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- ENGINE CORE --------------------------------------------------------

	/* @DOC The records of a TLS connection, over borrowed memory: ca::tls::server_engine or
	   ca::tls::client_engine without its allocator, H being the handshake of its side. Stays where it
	   is made; cleanup() before its memory goes.

	   Input holds, in order: plaintext not yet taken (application data, or the start of a handshake
	   message), then records not yet opened. Records are opened in place. */
	template <typename H>
	class basic_engine_core final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::basic_engine_core<H>;


			// -- private members --------------------------------------------

			ca::tls::crypto _crypto;
			H _handshake;
			ca::tls::impl::record_keys _reads;
			ca::tls::impl::record_keys _writes;
			ca::byte* _in;
			ca::byte* _out;
			ca::usz _text_at;
			ca::usz _text_end;
			ca::usz _raw_at;
			ca::usz _raw_end;
			ca::usz _out_at;
			ca::usz _out_end;
			ca::usz _skippable;
			ca::error _failure;
			bool _failed;
			bool _established;
			bool _peer_closed;
			bool _input_ended;
			bool _closed;
			bool _owes_update;
			bool _gathering;
			bool _changed;


		public:

			// -- public constants -------------------------------------------

			/* @DOC The largest text of a record. */
			static constexpr ca::usz MAX_TEXT = 16384U;

			/* @DOC Room for the largest record received. */
			static constexpr ca::usz INPUT = 5U + MAX_TEXT + 256U;

			/* @DOC Room kept in the output for what is sent beside application data. */
			static constexpr ca::usz RESERVE = 256U;

			/* @DOC Room for the largest record sent, and the reserve. */
			static constexpr ca::usz OUTPUT = 5U + MAX_TEXT + 1U + 16U + RESERVE;

			/* @DOC Bytes it works in. */
			static constexpr ca::usz MEMORY = INPUT + OUTPUT;


			// -- public lifecycle -------------------------------------------

			/* @DOC For a new connection, over MEMORY bytes at memory, handshake not begun. */
			basic_engine_core(void* memory, const H& handshake) noexcept;

			basic_engine_core(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			[[nodiscard]] auto is_established(void) const noexcept -> bool {
				return _established;
			}

			[[nodiscard]] auto protocol(void) const noexcept -> ca::sv::str {
				return _handshake.protocol();
			}

			/* @DOC Whether the peer is done sending: it said so, or its transport ended. */
			[[nodiscard]] auto input_ended(void) const noexcept -> bool {
				return _peer_closed || _input_ended;
			}

			/* @DOC Whether the peer said it is done sending. */
			[[nodiscard]] auto peer_closed(void) const noexcept -> bool {
				return _peer_closed;
			}

			[[nodiscard]] auto output(void) const noexcept -> ca::span<const ca::byte> {
				return ca::span<const ca::byte>{_out + _out_at, _out_end - _out_at};
			}

			[[nodiscard]] auto plaintext(void) const noexcept -> ca::span<const ca::byte> {
				return _established && !_gathering ? ca::span<const ca::byte>{_in + _text_at, _text_end - _text_at} : ca::span<const ca::byte>{};
			}


			// -- methods ----------------------------------------------------

			/* @DOC Says what comes first: once, before anything else. */
			[[nodiscard]] auto start(void) noexcept -> ca::result<void>;

			[[nodiscard]] auto input_window(void) noexcept -> ca::span<ca::byte>;

			auto received(ca::usz count) noexcept -> void;

			auto receive_end(void) noexcept -> void;

			[[nodiscard]] auto advance(void) noexcept -> ca::result<void>;

			auto consume(ca::usz count) noexcept -> void;

			[[nodiscard]] auto send(ca::span<const ca::byte> bytes) noexcept -> ca::usz;

			auto sent(ca::usz count) noexcept -> void;

			auto close(void) noexcept -> void;

			/* @DOC Forgets the keys. */
			auto cleanup(void) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _advance(void) noexcept -> ca::result<void>;

			[[nodiscard]] auto _open_record(ca::u8 type, ca::usz size) noexcept -> ca::result<void>;

			[[nodiscard]] auto _take_alert(ca::span<const ca::byte> text) noexcept -> ca::result<void>;

			[[nodiscard]] auto _take_messages(void) noexcept -> ca::result<void>;

			[[nodiscard]] auto _take_message(ca::span<const ca::byte> message) noexcept -> ca::result<bool>;

			[[nodiscard]] auto _answer_hello(ca::span<const ca::byte> message) noexcept -> ca::result<void> requires (!H::IS_CLIENT);

			[[nodiscard]] auto _take_hello(ca::span<const ca::byte> message) noexcept -> ca::result<bool> requires H::IS_CLIENT;

			[[nodiscard]] auto _end_handshake(void) noexcept -> ca::result<void> requires H::IS_CLIENT;

			[[nodiscard]] auto _room(ca::usz wanted) noexcept -> ca::usz;

			auto _put_plain(ca::u8 type, ca::usz size) noexcept -> void;

			[[nodiscard]] auto _put_sealed(ca::u8 type, ca::usz size) noexcept -> ca::result<void>;

			[[nodiscard]] auto _put_update(void) noexcept -> ca::result<void>;

			auto _put_alert(ca::tls::alert alert) noexcept -> void;

			auto _fail(ca::error error) noexcept -> void;

	}; // class basic_engine_core

	/* @DOC A server's side of a connection. */
	using engine_core = ca::tls::impl::basic_engine_core<ca::tls::impl::server_handshake>;

	/* @DOC A client's side of one. */
	using client_engine_core = ca::tls::impl::basic_engine_core<ca::tls::impl::client_handshake>;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_engine_core_hpp
