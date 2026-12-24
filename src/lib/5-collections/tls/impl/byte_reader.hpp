#ifndef ca_collections_tls_impl_byte_reader_hpp
#define ca_collections_tls_impl_byte_reader_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- BYTE READER --------------------------------------------------------

	/* @DOC Reads the big-endian fields of a message. Past the end it gives zeros and empty spans,
	   and is_whole() is false from then on: a message is read through, then checked once. */
	class byte_reader final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::byte_reader;


			// -- private members --------------------------------------------

			const ca::byte* _data;
			ca::usz _left;
			bool _whole;


		public:

			// -- public lifecycle -------------------------------------------

			explicit byte_reader(const ca::span<const ca::byte> bytes) noexcept
			: _data{bytes.data()}, _left{bytes.size()}, _whole{true} {
			}


			// -- accessors --------------------------------------------------

			/* @DOC Whether nothing is left. */
			[[nodiscard]] auto empty(void) const noexcept -> bool {
				return _left == 0U;
			}

			/* @DOC Whether nothing was read past the end. */
			[[nodiscard]] auto is_whole(void) const noexcept -> bool {
				return _whole;
			}


			// -- methods ----------------------------------------------------

			/* @DOC The next count bytes. */
			[[nodiscard]] auto take(const ca::usz count) noexcept -> ca::span<const ca::byte> {

				if (count > _left) {
					 _left = 0U;
					_whole = false;
					return ca::span<const ca::byte>{};
				}
				const ca::span<const ca::byte> taken{_data, count};
				_data += count;
				_left -= count;
				return taken;
			}

			/* @DOC A number of size bytes, at most 4. */
			[[nodiscard]] auto number(const ca::usz size) noexcept -> ca::u32 {

				ca::u32 value = 0U;
				for (const ca::byte b : this->take(size))
					value = value << 8U | b;
				return value;
			}

			/* @DOC The bytes after a size of size bytes. */
			[[nodiscard]] auto vector(const ca::usz size) noexcept -> ca::span<const ca::byte> {
				return this->take(this->number(size));
			}

	}; // class byte_reader

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_byte_reader_hpp
