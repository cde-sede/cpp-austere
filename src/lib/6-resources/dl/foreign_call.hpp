/* @DOC ca::dl::foreign_call: calls a function of a library the host's loader loaded
   (dl::foreign_library), under the thread pointer its libc expects. */
#ifndef ca_resources_dl_foreign_call_hpp
#define ca_resources_dl_foreign_call_hpp

#include "1-primitives/integers/u64.hpp"
#include "1-primitives/traits/is_void.hpp"
#include "1-primitives/traits/type_identity.hpp"
#include "6-resources/dl/impl/foreign.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DL -----------------------------------------------------------------

	namespace dl {


		// -- FOREIGN CALL ---------------------------------------------------

		/* @DOC function(arguments...), function being code of a dl::foreign_library or of what
		   it loaded: a symbol found in one, or a pointer such a function returned. In a
		   program libc started it is the plain call. In one ca's runtime started, the thread
		   pointer is switched to the one the host's libc set up, the function called and
		   ca's put back, with every signal blocked meanwhile (but 32 and 33, which glibc
		   keeps for itself): a handler of ca's never runs under the foreign thread pointer,
		   and threads the library starts inherit the blocked mask, so signals sent to the
		   process only reach ca's threads. A dl::foreign_section blocks them once for many
		   calls. Only the thread that loaded the first foreign library may call: it traps
		   on another one (dl::foreign_callable() tells), and from a function foreign code
		   called back. Arguments convert to the parameter types before the switch; the
		   arguments of a variadic function are passed as given, the named ones converted
		   by the call. Nothing unwinds through it. */
		template <typename R, typename... As, bool N>
		auto foreign_call(R (*const function)(As...) noexcept(N), const ca::type_identity<As>... arguments) noexcept -> R {

			if (ca::dl::impl::foreign_direct())
				return function(arguments...);
			const auto through = reinterpret_cast<R (*)(As...)>(&ca::dl::impl::foreign_trampoline);
			const ca::u64 mask = ca::dl::impl::foreign_enter(reinterpret_cast<void (*)(void)>(function));
			if constexpr (ca::is_void<R>) {
				through(arguments...);
				ca::dl::impl::foreign_leave(mask);
			}
			else {
				const R result = through(arguments...);
				ca::dl::impl::foreign_leave(mask);
				return result;
			}
		}

		template <typename R, typename... As, bool N, typename... Bs>
		auto foreign_call(R (*const function)(As..., ...) noexcept(N), const Bs... arguments) noexcept -> R {

			if (ca::dl::impl::foreign_direct())
				return function(arguments...);
			const auto through = reinterpret_cast<R (*)(As..., ...)>(&ca::dl::impl::foreign_trampoline);
			const ca::u64 mask = ca::dl::impl::foreign_enter(reinterpret_cast<void (*)(void)>(function));
			if constexpr (ca::is_void<R>) {
				through(arguments...);
				ca::dl::impl::foreign_leave(mask);
			}
			else {
				const R result = through(arguments...);
				ca::dl::impl::foreign_leave(mask);
				return result;
			}
		}

	} // namespace dl

} // namespace ca

#endif // ca_resources_dl_foreign_call_hpp
