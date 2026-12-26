#ifndef ca_system_file_impl_native_object_hpp
#define ca_system_file_impl_native_object_hpp

#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- NATIVE OBJECT --------------------------------------------------

		namespace impl {

			struct native_object;

			/* @DOC What an object behind a descriptor does; a null one is errc::not_supported (_ready:
			   an object nothing can watch). */
			struct object_operations_table final {
					using self = ca::sys::impl::object_operations_table;
					auto (*_read)(ca::sys::impl::native_object& object, ca::span<ca::byte> buffer) noexcept -> ca::result<ca::usz>;
					auto (*_write)(ca::sys::impl::native_object& object, ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

					/* @DOC The sys::epoll_events that hold now among wanted, error and hangup. */
					auto (*_ready)(ca::sys::impl::native_object& object, ca::u32 wanted) noexcept -> ca::u32;

					/* @DOC A Windows handle set once any of wanted may hold, when _ready said none does;
					   null when none ever will, unannounced() when only looking again tells. */
					auto (*_waitable)(ca::sys::impl::native_object& object, ca::u32 wanted) noexcept -> void*;

					/* @DOC Releases what the object holds, itself included. */
					auto (*_close)(ca::sys::impl::native_object& object) noexcept -> ca::result<void>;
			}; // struct object_operations_table

			/* @DOC No handle: INVALID_HANDLE_VALUE. */
			[[nodiscard]] inline auto unannounced(void) noexcept -> void* {
				return reinterpret_cast<void*>(~ca::usz{0U});
			}

			/* @DOC First member of every object: its operations, and whether its calls wait. */
			struct native_object {
					using self = ca::sys::impl::native_object;
					const ca::sys::impl::object_operations_table* _operations;
					ca::atomic<bool> _nonblocking;
			}; // struct native_object

			/* @DOC A descriptor for object, which it owns from then on. errc::too_many_files when the
			   4096 slots are taken; object stays the caller's then. */
			[[nodiscard]] auto adopt_object(ca::sys::impl::native_object& object) noexcept -> ca::result<int>;

			/* @DOC The object behind fd, null when there is none. */
			[[nodiscard]] auto object_of(int fd) noexcept -> ca::sys::impl::native_object*;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_file_impl_native_object_hpp
