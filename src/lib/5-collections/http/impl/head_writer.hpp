#ifndef ca_collections_http_impl_head_writer_hpp
#define ca_collections_http_impl_head_writer_hpp

#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/impl/reason_of.hpp"
#include "5-collections/http/impl/token_bytes.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- HEAD WRITER --------------------------------------------------------

	/* @DOC Writes an HTTP/1 head, text after text, up to a limit; what does not fit is dropped and
	   remembered in _fits. */
	struct head_writer final {

			using self = ca::http::impl::head_writer;

			static constexpr ca::usz DECIMAL_DIGITS = 20U;

			char* _at;
			char* _limit;
			bool _fits;

			auto put(const ca::sv::str text) noexcept -> void {

				if (text.size() > static_cast<ca::usz>(_limit - _at)) [[unlikely]] {
					_fits = false;
					return;
				}
				ca::copy_bytes(_at, text.data(), text.size());
				_at += text.size();
			}

			/* @DOC name in lowercase. */
			auto put_name(const ca::sv::str name) noexcept -> void {

				if (name.size() > static_cast<ca::usz>(_limit - _at)) [[unlikely]] {
					_fits = false;
					return;
				}
				for (const char c : name)
					*_at++ = ca::http::impl::TOKEN_BYTES[c];
			}

			auto put_number(ca::u64 value) noexcept -> void {

				char digits[DECIMAL_DIGITS];
				ca::usz first = DECIMAL_DIGITS;
				do {
					digits[--first] = static_cast<char>('0' + value % 10U);
					value /= 10U;
				} while (value != 0U);
				this->put(ca::sv::str{digits + first, DECIMAL_DIGITS - first});
			}

			auto put_status(const ca::u32 status) noexcept -> void {

				this->put("HTTP/1.1 ");
				this->put_number(status);
				this->put(" ");
				this->put(ca::http::impl::reason_of(status));
				this->put("\r\n");
			}

			auto put_field(const ca::sv::str name, const ca::sv::str value) noexcept -> void {

				this->put_name(name);
				this->put(": ");
				this->put(value);
				this->put("\r\n");
			}

	}; // struct head_writer

} // namespace ca::http::impl

#endif // ca_collections_http_impl_head_writer_hpp
