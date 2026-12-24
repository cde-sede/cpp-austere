#ifndef ca_lifecycle_impl_run_releasing_hpp
#define ca_lifecycle_impl_run_releasing_hpp

#include "1-primitives/debug/recovery.hpp"
#include "1-primitives/debug/verdict.hpp"
#include "1-primitives/traits/invoke_result.hpp"
#include "1-primitives/traits/is_void.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- RUN RELEASING ------------------------------------------------------

	namespace impl {

		[[gnu::cold]] inline auto pass_trap(void*, const ca::impl::trap_info&) noexcept -> ca::verdict {
			return ca::verdict::pass;
		}

		template <typename Release>
		[[gnu::cold]] auto release_passed(void* const let_go, ca::impl::trap_info&) noexcept -> void {
			(*static_cast<Release*>(let_go))();
		}

		/* @DOC body(), then let_go(), returning what body returned. A trap inside body that an
		   outer context takes runs let_go on its way; one nobody takes stops the program where it
		   is, let_go not run. A context that only passes: a trap never lands here, so there is no
		   __builtin_setjmp, only a recovery point linked and unlinked. let_go must not trap. */
		template <typename Body, typename Release>
		[[gnu::always_inline]] inline auto run_releasing(Body& body, Release& let_go) noexcept -> ca::invoke_result<Body&> {

			ca::impl::recovery point;
			 point._parent = ca::impl::current_recovery;
			point._context = &let_go;
			point._handles = &ca::impl::pass_trap;
			 point._unwind = &ca::impl::release_passed<Release>;
			ca::impl::current_recovery = &point;
			if constexpr (ca::is_void<ca::invoke_result<Body&>>) {
				body();
				ca::impl::current_recovery = point._parent;
				let_go();
			}
			else {
				decltype(auto) value = body();
				ca::impl::current_recovery = point._parent;
				let_go();
				return value;
			}
		}

	} // namespace impl

} // namespace ca

#endif // ca_lifecycle_impl_run_releasing_hpp
