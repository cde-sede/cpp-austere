#ifndef ca_collections_tls_impl_byte_writer_hpp
#define ca_collections_tls_impl_byte_writer_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- BYTE WRITER --------------------------------------------------------

	/* @DOC Writes the big-endian fields of a message into memory its user knows is large enough. */
	class byte_writer final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::byte_writer;


			// -- private members --------------------------------------------

			ca::byte* _data;
			ca::usz _size;


		public:

			// -- public lifecycle -------------------------------------------

			explicit byte_writer(ca::byte* const data) noexcept
			: _data{data}, _size{0U} {
			}


			// -- accessors --------------------------------------------------

			/* @DOC What was written. */
			[[nodiscard]] auto written(void) const noexcept -> ca::span<const ca::byte> {
				return ca::span<const ca::byte>{_data, _size};
			}

			/* @DOC Where the next byte goes. */
			[[nodiscard]] auto end(void) const noexcept -> ca::byte* {
				return _data + _size;
			}


			// -- methods ----------------------------------------------------

			/* @DOC value over size bytes. */
			auto number(const ca::u32 value, const ca::usz size) noexcept -> void {

				for (ca::usz i = 0U; i < size; ++i)
					_data[_size + i] = static_cast<ca::byte>(value >> 8U * (size - 1U - i));
				_size += size;
			}

			auto bytes(const ca::span<const ca::byte> from) noexcept -> void {

				ca::copy_bytes(_data + _size, from.data(), from.size());
				_size += from.size();
			}

			/* @DOC count bytes were written at end(). */
			auto skip(const ca::usz count) noexcept -> void {
				_size += count;
			}

			/* @DOC Room for a size of size bytes, filled in by close once what it counts is written;
			   returns where it is. */
			[[nodiscard]] auto open(const ca::usz size) noexcept -> ca::usz {

				const ca::usz at = _size;
				_size += size;
				return at;
			}

			auto close(const ca::usz at, const ca::usz size) noexcept -> void {

				const ca::usz whole = _size;
				_size = at;
				this->number(static_cast<ca::u32>(whole - at - size), size);
				_size = whole;
			}

	}; // class byte_writer

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_byte_writer_hpp
