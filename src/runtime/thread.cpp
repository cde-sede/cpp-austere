/* The pthread entry points libca.a's hosted path names, for programs linked without libc: there
   ca::sys::thread runs on raw clone and never calls them. Each fails with errc::not_supported. */

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "3-system/error/errc.hpp"

#if ca_platform(linux) && ca_architecture(x86_64)

extern "C" {

	auto pthread_create(void*, const void*, void* (*)(void*), void*) noexcept -> int { // ns-leak: ignore
		return ca::errc::not_supported.code();
	}

	auto pthread_join(unsigned long, void**) noexcept -> int { // ns-leak: ignore
		return ca::errc::not_supported.code();
	}

	auto pthread_attr_init(void*) noexcept -> int { // ns-leak: ignore
		return ca::errc::not_supported.code();
	}

	auto pthread_attr_setstacksize(void*, unsigned long) noexcept -> int { // ns-leak: ignore
		return ca::errc::not_supported.code();
	}

	auto pthread_attr_destroy(void*) noexcept -> int { // ns-leak: ignore
		return ca::errc::not_supported.code();
	}

} // extern "C"

#endif
