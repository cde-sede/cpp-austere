/* @DOC ca::dl::foreign_library: a shared object loaded by the host's dynamic loader, for
   libraries that need the host's libc; owned until cleanup. */
#ifndef ca_resources_dl_foreign_library_hpp
#define ca_resources_dl_foreign_library_hpp

#include "1-primitives/debug/trap.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/foreign_binding.hpp"
#include "6-resources/dl/impl/foreign.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DL -----------------------------------------------------------------

	namespace dl {


		namespace impl {

			[[noreturn, gnu::cold, gnu::noinline]] inline auto assigned_over_open_foreign_library(void) noexcept -> void {
				ca::trap();
			}

		} // namespace impl


		// -- FOREIGN LIBRARY ------------------------------------------------

		/* @DOC A handle of the host's dlopen (RTLD_NOW): a library built against the host's
		   libc, which dl::library cannot load, with everything it needs and whatever it
		   loads itself later. In a program libc started it is the process's own dlopen. In
		   one ca's runtime started (no libc), the first make starts the host's dynamic
		   loader (glibc's ld-linux-x86-64.so.2, 2.34 or later) inside the process, once: it
		   loads libc.so.6 and gives the calling thread a second thread pointer, glibc's.
		   From then on that thread, and only it, loads foreign libraries and calls their
		   functions, each call through dl::foreign_call, which switches thread pointers.
		   The host's libc is a second C library in the process: it has its own heap, its
		   own environment (a copy of the pointers taken at the start) and its own streams,
		   and what it allocates is freed by it. Foreign code is not handed ca functions to
		   call back. At the program's exit, on that thread, the libraries' finalizers run
		   and the host's streams are flushed. A loader that cannot start a program (no
		   libc.so.6 next to it) ends the process, as it would at a program's start.
		   On Windows it is a module of LoadLibrary, the binding ignored, called from any
		   thread. */
		class foreign_library final {


			private:

				// -- private types ------------------------------------------

				using self = ca::dl::foreign_library;


				// -- private members ----------------------------------------

				void* _handle;


				// -- private lifecycle --------------------------------------

				constexpr explicit foreign_library(void* const handle) noexcept
				: _handle{handle} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC Owning nothing. */
				constexpr foreign_library(void) noexcept
				: _handle{nullptr} {
				}

				foreign_library(const self&) = delete;

				constexpr foreign_library(self&& other) noexcept
				: _handle{ca::exchange(other._handle, nullptr)} {
				}

				/* @DOC Loads name as the host's dlopen does: a path when it has a slash, else
				   searched for in LD_LIBRARY_PATH, ld.so.cache and the host's directories.
				   binding says whether later libraries may bind to its symbols
				   (foreign_binding::global, RTLD_GLOBAL). The report carries the loader's own
				   message; errc::no_entry for a missing file, errc::not_supported when the
				   host has no usable loader, errc::not_permitted on a thread other than the
				   one that loaded the first foreign library. */
				[[nodiscard]] static auto make(const ca::sv::str name, const ca::dl::foreign_binding binding = ca::dl::foreign_binding::local) noexcept -> ca::result<self, ca::report<>> {

					auto opened = ca::dl::impl::foreign_open(name, binding == ca::dl::foreign_binding::global);
					if (!opened)
						return ca::failure{ca::move(opened).error()};
					return self{*opened};
				}

				/* @DOC make, named for what it does. */
				[[nodiscard]] static auto open(const ca::sv::str name, const ca::dl::foreign_binding binding = ca::dl::foreign_binding::local) noexcept -> ca::result<self, ca::report<>> {
					return self::make(name, binding);
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				/* @DOC Takes other's library. Traps when this one is still open: cleanup() first. */
				auto operator=(self&& other) noexcept -> self& {

					if (this == &other)
						return *this;
					if (_handle != nullptr) [[unlikely]]
						ca::dl::impl::assigned_over_open_foreign_library();
					_handle = ca::exchange(other._handle, nullptr);
					return *this;
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto is_open(void) const noexcept -> bool {
					return _handle != nullptr;
				}

				/* @DOC The handle dlopen gave, for the host's own functions taking one; null
				   when not open. */
				[[nodiscard]] constexpr auto native(void) const noexcept -> void* {
					return _handle;
				}


				// -- methods ------------------------------------------------

				/* @DOC The address of the symbol named name, as the host's dlsym finds it in
				   the library and what it needs; a function among them is called through
				   dl::foreign_call. None when it is undefined, the library is not open, or
				   the calling thread may not call foreign code. */
				[[nodiscard]] auto find(const ca::sv::str name) const noexcept -> ca::optional<void*> {

					if (_handle == nullptr)
						return ca::optional<void*>{};
					return ca::dl::impl::foreign_find(_handle, name);
				}

				/* @DOC find, as a pointer to T: a function type (`find_as<int(int)>("f")`) or an
				   object type. */
				template <typename T>
				[[nodiscard]] auto find_as(const ca::sv::str name) const noexcept -> ca::optional<T*> {

					const auto found = this->find(name);
					if (!found)
						return ca::optional<T*>{};
					return ca::optional<T*>{reinterpret_cast<T*>(*found)};
				}

				/* @DOC Gives the handle back (dlclose): the host's loader unloads the library
				   when nothing else holds it. Not open afterwards, whatever the result;
				   errc::not_permitted on a thread that may not call foreign code. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					if (_handle == nullptr)
						return ca::result<void>{};
					return ca::dl::impl::foreign_close(ca::exchange(_handle, nullptr));
				}

		}; // class foreign_library

	} // namespace dl

} // namespace ca

#endif // ca_resources_dl_foreign_library_hpp
