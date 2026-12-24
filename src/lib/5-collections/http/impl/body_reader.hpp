#ifndef ca_collections_http_impl_body_reader_hpp
#define ca_collections_http_impl_body_reader_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- BODY READER --------------------------------------------------------

	/* @DOC What a body_reader found: bytes of the body, nothing without more input, the end of the
	   body, or framing it refuses. */
	enum class body_step : ca::u8 {
		bytes,
		more,
		done,
		failed,
	};


	/* @DOC Takes the framing of an HTTP/1 body off, for either side of a connection: a body of known
	   length, chunks, or everything until the peer closes. It keeps no bytes; the engine's input
	   buffer does. Strict where two readers of the same bytes could disagree: lines end with CR LF,
	   sizes are hexadecimal digits only, trailers are checked and dropped. */
	class body_reader final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::http::impl::body_reader;

			enum class state : ca::u8 {
				fixed,
				until_close,
				chunk_size_first,
				chunk_size,
				chunk_extension,
				chunk_size_lf,
				chunk_data,
				chunk_data_cr,
				chunk_data_lf,
				trailer_first,
				trailer_line,
				trailer_lf,
				last_lf,
				done,
			};


			// -- private members --------------------------------------------

			ca::u64 _max_body;
			ca::usz _max_trailers;
			ca::u64 _left;
			ca::u64 _total;
			ca::usz _framing;
			ca::u32 _refusal;
			state _state;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC For bodies up to max_body bytes, with up to max_trailers bytes of trailers. */
			constexpr body_reader(const ca::u64 max_body, const ca::usz max_trailers) noexcept
			: _max_body{max_body}, _max_trailers{max_trailers}, _left{0U}, _total{0U}, _framing{0U}, _refusal{0U}, _state{state::done} {
			}


			// -- accessors --------------------------------------------------

			/* @DOC Whether only the end of the connection ends the body. */
			[[nodiscard]] constexpr auto is_until_close(void) const noexcept -> bool {
				return _state == state::until_close;
			}

			/* @DOC The bytes a body of known length still has, 0 for the others. */
			[[nodiscard]] constexpr auto known_left(void) const noexcept -> ca::u64 {
				return _state == state::fixed ? _left : 0U;
			}

			/* @DOC The status naming why next() failed. */
			[[nodiscard]] constexpr auto refusal(void) const noexcept -> ca::u32 {
				return _refusal;
			}


			// -- methods ----------------------------------------------------

			/* @DOC The next body is length bytes. */
			constexpr auto start_fixed(const ca::u64 length) noexcept -> void {
				this->_start(length != 0U ? state::fixed : state::done, length);
			}

			/* @DOC The next body is in chunks. */
			constexpr auto start_chunked(void) noexcept -> void {
				this->_start(state::chunk_size_first, 0U);
			}

			/* @DOC The next body is all that comes. */
			constexpr auto start_until_close(void) noexcept -> void {
				this->_start(state::until_close, 0U);
			}

			/* @DOC Reads input from at up to end, moving at past what it read; bytes is the body found,
			   in place, for body_step::bytes. */
			[[nodiscard]] auto next(const char* const input, ca::usz& at, const ca::usz end, ca::span<const ca::byte>& bytes) noexcept -> ca::http::impl::body_step {
				return _state == state::done ? ca::http::impl::body_step::done : this->_next(input, at, end, bytes);
			}


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _next(const char* input, ca::usz& at, ca::usz end, ca::span<const ca::byte>& bytes) noexcept -> ca::http::impl::body_step;

			constexpr auto _start(const state first, const ca::u64 left) noexcept -> void {

				  _state = first;
				   _left = left;
				  _total = 0U;
				_framing = 0U;
			}

			[[nodiscard]] auto _frame(char c) noexcept -> ca::u32;

	}; // class body_reader

} // namespace ca::http::impl

#endif // ca_collections_http_impl_body_reader_hpp
