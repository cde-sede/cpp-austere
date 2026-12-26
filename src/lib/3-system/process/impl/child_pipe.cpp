#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/file/close.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/impl/pipe_end.hpp"
#include "3-system/io/pipe.hpp"
#include "3-system/process/impl/child_pipe.hpp"


[[nodiscard]] auto ca::sys::impl::child_pipe(const bool is_input) noexcept -> ca::result<ca::sys::pipe_ends> {

#if ca_platform(windows)
	const auto handles = ca::sys::impl::open_pipe(!is_input, is_input);
	if (!handles) [[unlikely]]
		return handles.propagate();
	const auto read = ca::sys::impl::adopt_pipe_end(handles->_read, true, false);
	const auto write = ca::sys::impl::adopt_pipe_end(handles->_write, false, false);
	if (read && write) [[likely]]
		return ca::sys::pipe_ends{*read, *write};
	if (read)
		static_cast<void>(ca::sys::close(*read));
	if (write)
		static_cast<void>(ca::sys::close(*write));
	return read ? write.propagate() : read.propagate();
#else
	static_cast<void>(is_input);
	return ca::sys::pipe(ca::fs::impl::CLOEXEC);
#endif
}
