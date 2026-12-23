#ifndef ca_system_io_impl_bounded_buffers_hpp
#define ca_system_io_impl_bounded_buffers_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "3-system/io/io_buffer.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- BOUNDED BUFFERS ------------------------------------------------

		namespace impl {

			/* @DOC The most bytes one read or write moves, as Linux bounds it. */
			inline constexpr ca::usz transfer_limit = 0x7ffff000U;

			/* @DOC The leading buffers that hold at most transfer_limit bytes together, for systems
			   that refuse a larger readv or writev (macOS) instead of moving a part. When the first
			   one that is not empty is itself larger, its start, kept in cut. */
			[[nodiscard]] constexpr auto bounded_buffers(const ca::span<const ca::sys::io_buffer> buffers, ca::sys::io_buffer& cut) noexcept -> ca::span<const ca::sys::io_buffer> {

				ca::usz total{0U};
				for (ca::usz i = 0U; i < buffers.size(); ++i) {
					const ca::sys::io_buffer& buffer = buffers.data()[i];
					if (buffer.size() > ca::sys::impl::transfer_limit - total) [[unlikely]] {
						if (total != 0U)
							return ca::span<const ca::sys::io_buffer>{buffers.data(), i};
						cut = ca::sys::io_buffer{ca::span<const ca::byte>{static_cast<const ca::byte*>(buffer.data()), ca::sys::impl::transfer_limit}};
						return ca::span<const ca::sys::io_buffer>{&cut, 1U};
					}
					total += buffer.size();
				}
				return buffers;
			}

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_io_impl_bounded_buffers_hpp
