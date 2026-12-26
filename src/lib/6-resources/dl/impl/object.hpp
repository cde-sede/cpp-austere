#ifndef ca_resources_dl_impl_object_hpp
#define ca_resources_dl_impl_object_hpp

#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/elf/dynamic_entry.hpp"
#include "3-system/elf/image.hpp"
#include "3-system/elf/program_header.hpp"
#include "3-system/pe/image.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/string/str.hpp"
#include "6-resources/dl/impl/supplier.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DL -----------------------------------------------------------------

	namespace dl {


		// -- OBJECT ---------------------------------------------------------

		namespace impl {

#if ca_platform(windows)

			using image_type = ca::pe::image;

			/* @DOC One DLL the loader mapped: where it came from, its image, the pages it owns, the
			   system's module whose thread-local storage it uses (null without any), the next
			   object told of threads, how many owners it has (libraries and the objects needing
			   it), the libraries it needs, and its lookup scope: itself, then what it needs that
			   the loader mapped, breadth first. */
			struct object final {

					using self = ca::dl::impl::object;

					ca::str _path;
					ca::pe::image _image;
					ca::span<ca::byte> _mapping;
					ca::u64 _device;
					ca::u64 _inode;
					const ca::byte* _thread_blocks;
					self* _next;
					ca::usz _references;
					ca::dynamic_array<ca::dl::impl::supplier> _suppliers;
					ca::dynamic_array<self*> _scope;
					bool _unwinds;
					bool _relocated;
					bool _initialized;

					/* @DOC The name in its export table, empty without one. */
					[[nodiscard]] auto soname(void) const noexcept -> ca::sv::str {
						return _image.name();
					}

					/* @DOC Frees its path and arrays; the pages are the loader's to unmap. */
					[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

						auto path = _path.cleanup();
						auto suppliers = _suppliers.cleanup();
						auto scope = _scope.cleanup();
						if (!path)
							return path;
						return suppliers ? scope : suppliers;
					}

			}; // struct object

#else

			using image_type = ca::elf::image;


			/* @DOC One shared object the loader mapped: where it came from, its program headers
			   (copied, so the image never depends on them being mapped), its image, the pages
			   it owns, its TLS module id (0 without thread-local storage), how many owners it has (libraries and the objects needing it), the
			   objects it needs, and its lookup scope: itself, then what it needs, breadth
			   first. */
			struct object final {

					using self = ca::dl::impl::object;

					ca::str _path;
					ca::dynamic_array<ca::elf::program_header> _segments;
					ca::elf::image _image;
					ca::span<ca::byte> _mapping;
					ca::u64 _device;
					ca::u64 _inode;
					ca::u64 _tls_module;
					ca::usz _references;
					ca::dynamic_array<self*> _needed;
					ca::dynamic_array<self*> _scope;
					bool _relocated;
					bool _initialized;

					/* @DOC Its DT_SONAME, empty without one. */
					[[nodiscard]] auto soname(void) const noexcept -> ca::sv::str {

						const auto offset = _image.value(ca::elf::dynamic_tags::soname);
						return offset ? _image.string(*offset) : ca::sv::str{};
					}

					/* @DOC Frees its path and arrays; the pages are the loader's to unmap. */
					[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

						auto path = _path.cleanup();
						auto segments = _segments.cleanup();
						auto needed = _needed.cleanup();
						auto scope = _scope.cleanup();
						if (!path)
							return path;
						if (!segments)
							return segments;
						return needed ? scope : needed;
					}

			}; // struct object

#endif

		} // namespace impl

	} // namespace dl

} // namespace ca

#endif // ca_resources_dl_impl_object_hpp
