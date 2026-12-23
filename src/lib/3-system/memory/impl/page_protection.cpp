#include "1-primitives/config/platform.hpp"
#include "3-system/memory/impl/page_protection.hpp"
#include "3-system/memory/protection.hpp"

#if ca_platform(windows)

#include <windows.h>


[[nodiscard]] auto ca::sys::impl::page_protection(const int protection) noexcept -> ca::u32 {

	const bool write = (protection & ca::sys::protection::write) != 0;
	if ((protection & ca::sys::protection::execute) != 0)
		return write ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
	if (write)
		return PAGE_READWRITE;
	return (protection & ca::sys::protection::read) != 0 ? PAGE_READONLY : PAGE_NOACCESS;
}

#endif
