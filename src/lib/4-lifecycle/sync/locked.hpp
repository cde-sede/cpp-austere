/* @DOC Performance: ca::locked costs what lock and unlock cost plus six stores and two accesses to
   the thread's innermost recovery point: no call, no setjmp, f inlined. */
#ifndef ca_lifecycle_sync_locked_hpp
#define ca_lifecycle_sync_locked_hpp

#include "1-primitives/traits/invoke_result.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "4-lifecycle/impl/run_releasing.hpp"
#include "4-lifecycle/sync/is_lockable.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LOCKED -------------------------------------------------------------

	/* @DOC f() with m locked, m unlocked after; returns what f returns. A trap inside f that an
	   outer context takes (ca::with, the root of a ca::thread) unlocks m on its way there, so the
	   other threads go on; what m protects is as f left it, half changed perhaps. */
	template <ca::is_lockable M, typename F>
	requires ca::is_invocable<F&>
	auto locked(M& m, F&& f) noexcept -> ca::invoke_result<F&> {

		auto unlock = [&m](void) noexcept -> void {
			m.unlock();
		};
		m.lock();
		return ca::impl::run_releasing(f, unlock);
	}

} // namespace ca

#endif // ca_lifecycle_sync_locked_hpp
