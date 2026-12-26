/* @DOC ca::pe::image: a PE32+ image (a program or a DLL of 64-bit Windows) as it is mapped. */
#ifndef ca_system_pe_image_hpp
#define ca_system_pe_image_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/pe/exported.hpp"
#include "3-system/pe/headers.hpp"
#include "3-system/pe/section_header.hpp"
#include "3-system/pe/tables.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PE -----------------------------------------------------------------

	namespace pe {


		namespace impl {

			inline constexpr ca::pe::headers no_headers{};

		} // namespace impl


		// -- IMAGE ----------------------------------------------------------

		/* @DOC A PE32+ image mapped as its headers ask: each section at its offset from the base.
		   Everything read stays inside the bytes given, so a malformed image gives empty
		   results. Owns nothing; the mapping must outlive it. */
		class image final {


			private:

				// -- private types ------------------------------------------

				using self = ca::pe::image;


				// -- private members ----------------------------------------

				ca::span<const ca::byte> _bytes;
				const ca::pe::headers* _headers;


				// -- private lifecycle --------------------------------------

				constexpr image(const ca::span<const ca::byte> bytes, const ca::pe::headers& headers) noexcept
				: _bytes{bytes}, _headers{&headers} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC No sections, nothing exported: every lookup finds nothing. */
				constexpr image(void) noexcept
				: _bytes{}, _headers{&ca::pe::impl::no_headers} {
				}

				/* @DOC The image mapped at bytes; none when they do not start with the headers of a
				   PE32+ one. */
				[[nodiscard]] static auto at(ca::span<const ca::byte> bytes) noexcept -> ca::optional<self>;


				// -- accessors ----------------------------------------------

				/* @DOC The mapping it reads. */
				[[nodiscard]] constexpr auto bytes(void) const noexcept -> ca::span<const ca::byte> {
					return _bytes;
				}

				/* @DOC Its headers, all zeros for an empty image. */
				[[nodiscard]] constexpr auto headers(void) const noexcept -> const ca::pe::headers& {
					return *_headers;
				}

				[[nodiscard]] auto sections(void) const noexcept -> ca::borrowed_slice<const ca::pe::section_header>;

				/* @DOC The table a data directory gives (pe::directories); empty without one, or when
				   it does not lie in the image. */
				[[nodiscard]] auto directory(ca::u32 index) const noexcept -> ca::span<const ca::byte>;

				/* @DOC The name a library gives itself in its export table; empty without one. */
				[[nodiscard]] auto name(void) const noexcept -> ca::sv::str;

				/* @DOC Its imports, a table for each library. */
				[[nodiscard]] auto imports(void) const noexcept -> ca::borrowed_slice<const ca::pe::import_table>;

				/* @DOC Its thread-local storage, whose addresses are those its base relocations left. */
				[[nodiscard]] auto thread_locals(void) const noexcept -> ca::optional<const ca::pe::thread_table&>;


				// -- methods ------------------------------------------------

				/* @DOC The size bytes at offset from the base, or null when they are not all inside or
				   not aligned to align. */
				[[nodiscard]] auto at_offset(ca::u64 offset, ca::u64 size, ca::u64 align = 1U) const noexcept -> const ca::byte*;

				/* @DOC The NUL-terminated string at offset, without its NUL; empty when it runs out of
				   the image. */
				[[nodiscard]] auto string(ca::u64 offset) const noexcept -> ca::sv::str;

				/* @DOC The entries before the 0 that ends the list at offset: the names or the slots of
				   an import_table. */
				[[nodiscard]] auto words(ca::u64 offset) const noexcept -> ca::borrowed_slice<const ca::u64>;

				/* @DOC What it exports under name. */
				[[nodiscard]] auto find(ca::sv::str name) const noexcept -> ca::optional<ca::pe::exported>;

				/* @DOC What it exports under ordinal. */
				[[nodiscard]] auto find(ca::u32 ordinal) const noexcept -> ca::optional<ca::pe::exported>;


			private:

				// -- private methods ----------------------------------------

				template <typename T>
				[[nodiscard]] auto _table(const ca::u64 offset, const ca::u64 count = 1U) const noexcept -> const T* {
					return reinterpret_cast<const T*>(this->at_offset(offset, count * sizeof(T), alignof(T)));
				}

				[[nodiscard]] auto _exports(void) const noexcept -> const ca::pe::export_table*;

				[[nodiscard]] auto _function(const ca::pe::export_table& table, ca::u32 index) const noexcept -> ca::optional<ca::pe::exported>;

		}; // class image

	} // namespace pe

} // namespace ca

#endif // ca_system_pe_image_hpp
