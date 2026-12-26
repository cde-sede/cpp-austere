#ifndef ca_system_net_impl_winsock_hpp
#define ca_system_net_impl_winsock_hpp

#include "1-primitives/integers/u64.hpp"
#include "3-system/file/impl/native_descriptor.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- WINSOCK --------------------------------------------------------

		namespace impl {

			/* @DOC The SOCKET behind fd, one of ca's: `is_socket(fd)`. */
			[[nodiscard]] constexpr auto socket_of(const int fd) noexcept -> ca::u64 {
				return static_cast<ca::u64>(fd & ca::sys::impl::NATIVE_MASK) << 2U;
			}

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_net_impl_winsock_hpp
