#ifndef ca_system_thread_impl_ulock_hpp
#define ca_system_thread_impl_ulock_hpp

#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"

#if ca_platform(macos)

/* @DOC macOS's futex, in libSystem since 10.12 without a header; what libc++ waits on. The public
   os_sync_wait_on_address needs 14.4. timeout is in microseconds, 0 for none. Returns -errno on
   failure under impl::ulock_no_errno. */
extern "C" auto __ulock_wait(ca::u32 operation, void* address, ca::u64 expected, ca::u32 timeout) noexcept -> int; // norm: ignore
extern "C" auto __ulock_wake(ca::u32 operation, void* address, ca::u64 thread) noexcept -> int; // norm: ignore


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- ULOCK ----------------------------------------------------------

		namespace impl {

			/* @DOC UL_COMPARE_AND_WAIT (a 32-bit word of this process), ULF_WAKE_ALL and
			   ULF_NO_ERRNO of xnu's <sys/ulock.h>. */
			inline constexpr ca::u32 ulock_compare_and_wait = 1U;
			inline constexpr ca::u32 ulock_wake_all = 0x100U;
			inline constexpr ca::u32 ulock_no_errno = 0x1000000U;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif

#endif // ca_system_thread_impl_ulock_hpp
