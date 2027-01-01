#ifndef ca_collections_tls_impl_der_reader_hpp
#define ca_collections_tls_impl_der_reader_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- DER READER ---------------------------------------------------------

	/* @DOC What DER elements are named by, those read here. */
	inline constexpr ca::byte DER_BOOLEAN      = 0x01U;
	inline constexpr ca::byte DER_INTEGER      = 0x02U;
	inline constexpr ca::byte DER_BIT_STRING   = 0x03U;
	inline constexpr ca::byte DER_OCTET_STRING = 0x04U;
	inline constexpr ca::byte DER_OBJECT       = 0x06U;
	inline constexpr ca::byte DER_UTC_TIME     = 0x17U;
	inline constexpr ca::byte DER_TIME         = 0x18U;
	inline constexpr ca::byte DER_SEQUENCE     = 0x30U;

	/* @DOC Reads the elements of a DER encoding (X.690) one after the other: keys, signatures.
	   Sizes are the shortest that say them, of at most two bytes, never indefinite; a first failure
	   makes every later read empty, so that ok() is asked once at the end. */
	class der_reader final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::der_reader;


			// -- private members --------------------------------------------

			const ca::byte* _at;
			const ca::byte* _end;
			bool _ok;


		public:

			// -- public lifecycle -------------------------------------------

			explicit constexpr der_reader(const ca::span<const ca::byte> bytes) noexcept
			: _at{bytes.data()}, _end{bytes.data() + bytes.size()}, _ok{true} {
			}


			// -- accessors --------------------------------------------------

			/* @DOC Whether every read so far found what it asked for. */
			[[nodiscard]] constexpr auto ok(void) const noexcept -> bool {
				return _ok;
			}

			/* @DOC Whether nothing is left; and so ok() && empty() is a whole encoding read. */
			[[nodiscard]] constexpr auto empty(void) const noexcept -> bool {
				return _at == _end;
			}

			/* @DOC The type of the next element; 0 when there is none. */
			[[nodiscard]] constexpr auto next(void) const noexcept -> ca::byte {
				return _ok && _at != _end ? *_at : ca::byte{0U};
			}


			// -- methods ----------------------------------------------------

			/* @DOC The contents of the next element, which must be of this type. */
			[[nodiscard]] constexpr auto element(const ca::byte type) noexcept -> ca::span<const ca::byte> {

				const ca::usz left = static_cast<ca::usz>(_end - _at);
				if (!_ok || left < 2U || _at[0] != type) {
					_ok = false;
					return {};
				}
				ca::usz header = 2U;
				ca::usz size = _at[1];
				if (size == 0x81U && left >= 3U && _at[2] >= 0x80U) {
					header = 3U;
					  size = _at[2];
				}
				else if (size == 0x82U && left >= 4U && _at[2] != 0U) {
					header = 4U;
					  size = static_cast<ca::usz>(_at[2]) << 8U | _at[3];
				}
				else if (size >= 0x80U) {
					_ok = false;
					return {};
				}
				if (size > left - header) {
					_ok = false;
					return {};
				}
				const ca::span<const ca::byte> contents{_at + header, size};
				_at += header + size;
				return contents;
			}

			/* @DOC The next element whole, its type and size included, which must be of this type. */
			[[nodiscard]] constexpr auto whole(const ca::byte type) noexcept -> ca::span<const ca::byte> {

				const ca::byte* const from = _at;
				(void)this->element(type);
				if (!_ok)
					return {};
				return ca::span<const ca::byte>{from, static_cast<ca::usz>(_at - from)};
			}

			/* @DOC The contents of the next element, of whatever type. */
			[[nodiscard]] constexpr auto any(void) noexcept -> ca::span<const ca::byte> {
				return this->element(this->next());
			}

			/* @DOC The contents of the next element if it is of this type; nothing, and no failure,
			   when it is not: a field that may be absent. */
			[[nodiscard]] constexpr auto maybe(const ca::byte type) noexcept -> ca::span<const ca::byte> {
				return this->next() == type ? this->element(type) : ca::span<const ca::byte>{};
			}

			/* @DOC The magnitude of the next element, a positive INTEGER written the shortest way,
			   without its leading zero byte. */
			[[nodiscard]] constexpr auto positive(void) noexcept -> ca::span<const ca::byte> {

				const ca::span<const ca::byte> digits = this->element(ca::tls::impl::DER_INTEGER);
				if (digits.empty() || digits[0U] >= 0x80U || (digits.size() > 1U && digits[0U] == 0U && digits[1U] < 0x80U)) {
					_ok = false;
					return {};
				}
				return digits[0U] == 0U ? digits.without_prefix(1U) : digits;
			}

	}; // class der_reader

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_der_reader_hpp
