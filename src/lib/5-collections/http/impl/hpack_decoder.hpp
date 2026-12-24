#ifndef ca_collections_http_impl_hpack_decoder_hpp
#define ca_collections_http_impl_hpack_decoder_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- HPACK DECODER ------------------------------------------------------

	/* @DOC Where decoded fields go: up to _max_fields at _fields, their text in _max_text bytes at
	   _text, and what came of it. */
	struct field_list final {

			using self = ca::http::impl::field_list;

			ca::http::field* _fields;
			char* _text;
			ca::usz _max_fields;
			ca::usz _max_text;
			ca::usz _count;
			ca::usz _used;
			ca::usz _size;
			bool _too_large;

	}; // struct field_list


	/* @DOC Decodes the header blocks of an HTTP/2 connection (HPACK, RFC 7541), one after the other:
	   it keeps the fields the peer has it remember, up to 4096 bytes as the RFC counts them. */
	class hpack_decoder final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::http::impl::hpack_decoder;

			struct entry final {

					using self = entry;

					ca::u32 _at;
					ca::u32 _name;
					ca::u32 _value;

			}; // struct entry


			// -- private constants ------------------------------------------

			static constexpr ca::usz MAX_SIZE = 4096U;
			static constexpr ca::usz ENTRY_COST = 32U;
			static constexpr ca::usz MAX_ENTRIES = MAX_SIZE / ENTRY_COST;


			// -- private members --------------------------------------------

			const ca::byte* _data;
			const ca::byte* _data_end;
			ca::usz _limit;
			ca::usz _size;
			ca::usz _first;
			ca::usz _count;
			ca::usz _text_end;
			entry _entries[MAX_ENTRIES];
			char _text[2U * MAX_SIZE];
			char _spill[MAX_SIZE];


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Remembering nothing. */
			hpack_decoder(void) noexcept;

			hpack_decoder(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- methods ----------------------------------------------------

			/* @DOC Decodes a whole block into list, which is emptied first. A list too large for it is
			   marked so and holds the fields before, the block still being decoded for what it has
			   remembered. False when the block is malformed: the connection cannot go on. */
			[[nodiscard]] auto decode(ca::span<const ca::byte> block, ca::http::impl::field_list& list) noexcept -> bool;


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _number(ca::u32 prefix, ca::usz& value) noexcept -> bool;

			[[nodiscard]] auto _string(char* out, ca::usz room, ca::usz& size) noexcept -> bool;

			[[nodiscard]] auto _find(ca::usz index, ca::sv::str& name, ca::sv::str& value) const noexcept -> bool;

			[[nodiscard]] auto _literal(ca::usz index, bool remembered, ca::http::impl::field_list& list) noexcept -> bool;

			[[nodiscard]] auto _read(ca::usz index, char* out, ca::usz room, ca::usz& name, ca::usz& value) noexcept -> bool;

			auto _add(ca::sv::str name, ca::sv::str value, ca::http::impl::field_list& list) noexcept -> void;

			auto _remember(ca::sv::str name, ca::sv::str value) noexcept -> void;

			auto _shrink(ca::usz limit) noexcept -> void;

	}; // class hpack_decoder

} // namespace ca::http::impl

#endif // ca_collections_http_impl_hpack_decoder_hpp
