#ifndef ca_system_pe_impl_native_hpp
#define ca_system_pe_impl_native_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PE -----------------------------------------------------------------

	namespace pe {


		// -- NATIVE ---------------------------------------------------------

		/* What the loaders of ca::dl ask of Windows, and only defined there. A module is an HMODULE,
		   one the system's own loader keeps; each one given is a reference for free_module. */
		namespace impl {

			/* Longest path, in UTF-8 and with its NUL, module_directory gives. */
			inline constexpr ca::usz DIRECTORY_CAPACITY = 4096U;

			/* The image in the file open at fd, mapped as its headers ask (SEC_IMAGE): each section
			   with its protection, private once written. errc::invalid_argument when the system
			   finds no valid image there. */
			[[nodiscard]] auto map_file(int fd) noexcept -> ca::result<ca::span<ca::byte>>;

			[[nodiscard]] auto unmap_file(ca::span<ca::byte> image) noexcept -> ca::result<void>;

			/* Whether the file open at fd lies in the Windows directory. */
			[[nodiscard]] auto is_system_file(int fd) noexcept -> bool;

			/* After the last write to the code of image. */
			auto flush_code(ca::span<const ca::byte> image) noexcept -> void;

			/* Gives the unwinder the size bytes of function entries of the image at base. */
			[[nodiscard]] auto add_functions(const ca::byte* entries, ca::usz size, const ca::byte* base) noexcept -> bool;

			auto remove_functions(const ca::byte* entries) noexcept -> void;

			/* The running program, as mapped. */
			[[nodiscard]] auto program(void) noexcept -> ca::span<const ca::byte>;

			/* The directory of the running program, without a last separator. */
			[[nodiscard]] auto program_directory(char (&into)[DIRECTORY_CAPACITY]) noexcept -> ca::result<ca::usz>;

			/* The module named name (a file name) the process already has; null without one. */
			[[nodiscard]] auto loaded_module(const char* name) noexcept -> void*;

			/* The system's library named name, loaded if it is not yet; null without one. */
			[[nodiscard]] auto system_module(const char* name) noexcept -> void*;

			/* LoadLibrary: a path, next to which what it needs is searched for first, or a name to
			   search for as the system does. */
			[[nodiscard]] auto open_module(const char* name) noexcept -> ca::result<void*>;

			[[nodiscard]] auto free_module(void* module) noexcept -> ca::result<void>;

			/* What module exports under name, or under ordinal; null when nothing. */
			[[nodiscard]] auto module_symbol(void* module, const char* name) noexcept -> void*;

			[[nodiscard]] auto module_symbol(void* module, ca::u32 ordinal) noexcept -> void*;

			/* The library whose file is bytes, loaded by the system through a temporary file that
			   free_bytes deletes. */
			[[nodiscard]] auto load_bytes(ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::span<const ca::byte>>;

			[[nodiscard]] auto free_bytes(const ca::byte* image) noexcept -> ca::result<void>;

		} // namespace impl

	} // namespace pe

} // namespace ca

#endif // ca_system_pe_impl_native_hpp
