#ifndef ca_services_http_impl_protocol_hpp
#define ca_services_http_impl_protocol_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/event.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/h1_core.hpp"
#include "5-collections/http/impl/h2_core.hpp"
#include "5-collections/http/request.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- PROTOCOL -----------------------------------------------------------

	/* @DOC The engine of a connection: HTTP/1's until upgrade() puts an HTTP/2 one in its place. The
	   calls are the engines' own; those about an exchange name it by its stream. */
	class protocol final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::http::impl::protocol;


			// -- private members --------------------------------------------

			ca::http::impl::h1_core _h1;
			ca::http::impl::h2_core* _h2;


		public:

			// -- public lifecycle -------------------------------------------

			explicit protocol(const ca::http::impl::h1_core& engine) noexcept
			: _h1{engine}, _h2{nullptr} {
			}

			protocol(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			/* @DOC The HTTP/1 engine. */
			[[nodiscard]] auto h1(void) noexcept -> ca::http::impl::h1_core& {
				return _h1;
			}

			/* @DOC The HTTP/2 engine, null when HTTP/1 is spoken. */
			[[nodiscard]] auto h2(void) const noexcept -> ca::http::impl::h2_core* {
				return _h2;
			}

			auto upgrade(ca::http::impl::h2_core* const engine) noexcept -> void {
				_h2 = engine;
			}

			[[nodiscard]] auto request(const ca::u64 stream) const noexcept -> const ca::http::request& {
				return _h2 != nullptr ? _h2->find(stream)->_request : _h1.request();
			}

			[[nodiscard]] auto waits_for(void) const noexcept -> ca::http::impl::h1_wait {
				return _h2 != nullptr ? _h2->waits_for() : _h1.waits_for();
			}

			/* @DOC What tells one request being received from the next: the last stream. */
			[[nodiscard]] auto progress(void) const noexcept -> ca::u64 {
				return _h2 != nullptr ? _h2->last_stream() : _h1.stream();
			}

			[[nodiscard]] auto wants_input(void) const noexcept -> bool {
				return _h2 != nullptr ? _h2->wants_input() : _h1.wants_input();
			}

			[[nodiscard]] auto input_ended(void) const noexcept -> bool {
				return _h2 != nullptr ? _h2->input_ended() : _h1.input_ended();
			}

			[[nodiscard]] auto is_finished(void) const noexcept -> bool {
				return _h2 != nullptr ? _h2->is_finished() : _h1.is_finished();
			}

			[[nodiscard]] auto response_begun(const ca::u64 stream) const noexcept -> bool {
				return _h2 != nullptr ? _h2->response_begun(stream) : _h1.response_begun(stream);
			}

			[[nodiscard]] auto response_done(const ca::u64 stream) const noexcept -> bool {
				return _h2 != nullptr ? _h2->response_done(stream) : _h1.response_done();
			}

			[[nodiscard]] auto output(void) const noexcept -> ca::span<const char> {
				return _h2 != nullptr ? _h2->output() : _h1.output();
			}

			[[nodiscard]] auto sendable(const ca::u64 stream) const noexcept -> ca::usz {
				return _h2 != nullptr ? _h2->sendable(stream) : _h1.sendable();
			}


			// -- input ------------------------------------------------------

			[[nodiscard]] auto input_window(void) noexcept -> ca::span<char> {
				return _h2 != nullptr ? _h2->input_window() : _h1.input_window();
			}

			auto received(const ca::usz count) noexcept -> void {

				if (_h2 != nullptr)
					_h2->received(count);
				else
					_h1.received(count);
			}

			auto receive_end(void) noexcept -> void {

				if (_h2 != nullptr)
					_h2->receive_end();
				else
					_h1.receive_end();
			}

			[[nodiscard]] auto next_event(void) noexcept -> ca::result<ca::optional<ca::http::event>> {
				return _h2 != nullptr ? _h2->next_event() : _h1.next_event();
			}

			[[nodiscard]] auto consume(const ca::u64 stream, const ca::usz count) noexcept -> ca::result<void> {
				return _h2 != nullptr ? _h2->consume(stream, count) : _h1.consume(stream, count);
			}


			// -- output -----------------------------------------------------

			[[nodiscard]] auto begin(const ca::u64 stream, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::optional<ca::u64> length, const ca::sv::str date) noexcept -> ca::result<void> {
				return _h2 != nullptr ? _h2->begin(stream, status, fields, length, date) : _h1.begin(stream, status, fields, length, date);
			}

			[[nodiscard]] auto send(const ca::u64 stream, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {
				return _h2 != nullptr ? _h2->send(stream, bytes) : _h1.send(stream, bytes);
			}

			[[nodiscard]] auto finish(const ca::u64 stream) noexcept -> ca::result<void> {
				return _h2 != nullptr ? _h2->finish(stream) : _h1.finish(stream);
			}

			[[nodiscard]] auto respond(const ca::u64 stream, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::span<const ca::byte> body, const ca::sv::str date) noexcept -> ca::result<void> {
				return _h2 != nullptr ? _h2->respond(stream, status, fields, body, date) : _h1.respond(stream, status, fields, body, date);
			}

			auto sent(const ca::usz count) noexcept -> void {

				if (_h2 != nullptr)
					_h2->sent(count);
				else
					_h1.sent(count);
			}

			auto close_after(void) noexcept -> void {

				if (_h2 != nullptr)
					_h2->close_after();
				else
					_h1.close_after();
			}

			auto refuse(const ca::u32 status) noexcept -> void {

				if (_h2 != nullptr)
					_h2->refuse(status);
				else
					_h1.refuse(status);
			}

	}; // class protocol

} // namespace ca::http::impl

#endif // ca_services_http_impl_protocol_hpp
