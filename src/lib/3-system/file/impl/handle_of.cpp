#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/impl/handle_of.hpp"

#if ca_platform(windows)

#include <io.h>
#include <stdint.h>


/* _get_osfhandle: -1 for a bad descriptor, -2 for a standard one without a stream. */
[[nodiscard]] auto ca::sys::impl::handle_of(const int fd) noexcept -> ca::result<void*> {

	const intptr_t handle = fd < 0 ? -1 : ::_get_osfhandle(fd);
	if (handle == -1 || handle == -2) [[unlikely]] {
		ca::sys::set_last_error(ca::errc::bad_descriptor);
		return ca::failure{ca::errc::bad_descriptor};
	}
	return reinterpret_cast<void*>(handle);
}

#endif
