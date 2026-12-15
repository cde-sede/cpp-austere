#include "1-primitives/utility/offset_of.hpp"
#include "3-system/io/io_buffer.hpp"

#include <sys/uio.h>


namespace ca {


	namespace sys {


		namespace impl {

			struct io_buffer_layout final {
					using self = ca::sys::impl::io_buffer_layout;
					static_assert(sizeof(ca::sys::io_buffer) == sizeof(::iovec) && alignof(ca::sys::io_buffer) == alignof(::iovec));
					static_assert(ca_offset_of(ca::sys::io_buffer, _data) == ca_offset_of(::iovec, iov_base));
					static_assert(ca_offset_of(ca::sys::io_buffer, _size) == ca_offset_of(::iovec, iov_len));
			}; // struct io_buffer_layout

		} // namespace impl

	} // namespace sys

} // namespace ca
