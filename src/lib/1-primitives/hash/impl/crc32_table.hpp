#ifndef ca_primitives_hash_impl_crc32_table_hpp
#define ca_primitives_hash_impl_crc32_table_hpp

#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- CRC32 TABLE --------------------------------------------------------

	namespace impl {

		/* @DOC The CRC-32 of every byte followed by 0 to 7 zero bytes: _rows[k][b]. Eight rows let
		   crc32 take eight bytes a step (slicing by 8). */
		struct crc32_table final {

				using self = ca::impl::crc32_table;

				ca::u32 _rows[8][256];

				consteval crc32_table(void) noexcept
				: _rows{} {

					for (ca::u32 value = 0U; value < 256U; ++value) {
						ca::u32 crc = value;
						for (int bit = 0; bit < 8; ++bit)
							crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xEDB8'8320U : 0U);
						_rows[0][value] = crc;
					}
					for (ca::usz row = 1U; row < 8U; ++row) {
						for (ca::usz value = 0U; value < 256U; ++value)
							_rows[row][value] = (_rows[row - 1U][value] >> 8U) ^ _rows[0][_rows[row - 1U][value] & 0xFFU];
					}
				}

		}; // struct crc32_table

		inline constexpr ca::impl::crc32_table crc32_rows{};

	} // namespace impl

} // namespace ca

#endif // ca_primitives_hash_impl_crc32_table_hpp
