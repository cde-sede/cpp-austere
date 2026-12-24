#ifndef ca_collections_http_impl_hpack_writer_hpp
#define ca_collections_http_impl_hpack_writer_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/impl/static_table.hpp"
#include "5-collections/http/impl/token_bytes.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- HPACK WRITER -------------------------------------------------------

	/* @DOC Writes a header block into memory its user knows is large enough. Nothing is remembered
	   across blocks, which the first bytes of each say, so that no state is kept for a peer and no
	   secret of one response shows in the size of another; names of the static table are indexed. */
	struct hpack_writer final {

			using self = ca::http::impl::hpack_writer;

			/* @DOC The most a field takes beside its text, and a block beside its fields. */
			static constexpr ca::usz OVERHEAD = 12U;

			ca::byte* _at;

			/* @DOC The start of a response's block. */
			auto put_status(const ca::u32 status) noexcept -> void {

				*_at++ = 0x20U;
				const char digits[3] = {static_cast<char>('0' + status / 100U), static_cast<char>('0' + status / 10U % 10U), static_cast<char>('0' + status % 10U)};
				for (ca::usz i = 8U; i <= 14U; ++i)
					if (ca::http::impl::static_field(i).value() == ca::sv::str{digits, 3U}) {
						*_at++ = static_cast<ca::byte>(0x80U | i);
						return;
					}
				*_at++ = 0x08U;
				this->_put_string(ca::sv::str{digits, 3U});
			}

			/* @DOC A field, its name put in lowercase. */
			auto put_field(const ca::sv::str name, const ca::sv::str value) noexcept -> void {

				const ca::usz known = ca::http::impl::static_name(name);
				this->_put_number(0U, 4U, known);
				if (known == 0U) {
					this->_put_string(name);
					for (ca::byte* c = _at - name.size(); c != _at; ++c)
						*c = static_cast<ca::byte>(ca::http::impl::TOKEN_BYTES[static_cast<char>(*c)]);
				}
				this->_put_string(value);
			}

			/* @DOC value in what prefix leaves of a byte that starts with bits, and more as needed. */
			auto _put_number(const ca::byte bits, const ca::u32 prefix, ca::usz value) noexcept -> void {

				const ca::usz most = (ca::usz{1U} << prefix) - 1U;
				if (value < most) {
					*_at++ = static_cast<ca::byte>(bits | value);
					return;
				}
				*_at++ = static_cast<ca::byte>(bits | most);
				for (value -= most; value >= 128U; value >>= 7U)
					*_at++ = static_cast<ca::byte>(value | 0x80U);
				*_at++ = static_cast<ca::byte>(value);
			}

			auto _put_string(const ca::sv::str text) noexcept -> void {

				this->_put_number(0U, 7U, text.size());
				ca::copy_bytes(_at, text.data(), text.size());
				_at += text.size();
			}

	}; // struct hpack_writer

} // namespace ca::http::impl

#endif // ca_collections_http_impl_hpack_writer_hpp
