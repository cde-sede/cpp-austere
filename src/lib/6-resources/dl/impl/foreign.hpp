#ifndef ca_resources_dl_impl_foreign_hpp
#define ca_resources_dl_impl_foreign_hpp

#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/syscall/auxiliary.hpp"
#include "5-collections/trace/report.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DL -----------------------------------------------------------------

	namespace dl {


		// -- FOREIGN --------------------------------------------------------

		namespace impl {

			/* @DOC Whether foreign code runs as it is, with no thread pointer to switch: in a
			   program libc started, where the host's loader and its libc are the process's
			   own; always on Windows. */
			[[nodiscard]] inline auto foreign_direct(void) noexcept -> bool {
				return ca_platform(windows) || ca::syscall::impl::auxiliary_vector == nullptr;
			}

			/* @DOC dlopen(name, RTLD_NOW, plus RTLD_GLOBAL when global) by the host's loader,
			   started on the first call; the report carries dlerror's text. */
			[[nodiscard]] auto foreign_open(ca::sv::str name, bool global) noexcept -> ca::result<void*, ca::report<>>;

			/* @DOC dlsym(handle, name); none when it gives null. */
			[[nodiscard]] auto foreign_find(void* handle, ca::sv::str name) noexcept -> ca::optional<void*>;

			/* @DOC dlclose(handle). */
			[[nodiscard]] auto foreign_close(void* handle) noexcept -> ca::result<void>;

			/* @DOC Whether the calling thread may call foreign code: any thread when
			   foreign_direct, else only the one that started the host's loader. */
			[[nodiscard]] auto foreign_callable(void) noexcept -> bool;

			/* @DOC Before a call through foreign_trampoline, never when foreign_direct: traps
			   unless foreign_callable, makes target what the trampoline calls, blocks the
			   thread's signals and returns the mask they had, for foreign_leave (untouched
			   under foreign_hold). */
			[[nodiscard]] auto foreign_enter(void (*target)(void)) noexcept -> ca::u64;

			/* @DOC After the call: puts the signal mask back. */
			auto foreign_leave(ca::u64 mask) noexcept -> void;

			/* @DOC Opens a dl::foreign_section: traps unless foreign_callable; the first one
			   open blocks the thread's signals and keeps the mask they had, and
			   foreign_enter and foreign_leave leave the mask alone while one is open.
			   Nothing when foreign_direct. */
			auto foreign_hold(void) noexcept -> void;

			/* @DOC Closes one: the last one open puts the kept mask back. */
			auto foreign_release(void) noexcept -> void;

			/* @DOC Called as the function given to foreign_enter would be, with its arguments:
			   sets the thread pointer the host's libc expects, calls it, sets ca's back and
			   returns what it returned. Written in assembly: it touches no argument or result
			   register and leaves the stack arguments where the callee looks for them. */
			auto foreign_trampoline(void) noexcept -> void;

		} // namespace impl

	} // namespace dl

} // namespace ca

#endif // ca_resources_dl_impl_foreign_hpp
