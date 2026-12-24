#ifndef ca_resources_process_impl_gather_hpp
#define ca_resources_process_impl_gather_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/numeric/mul_overflow.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/read.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/poll.hpp"
#include "3-system/io/poll_entry.hpp"
#include "3-system/io/poll_events.hpp"
#include "3-system/process/write_no_signal.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/string/basic_str.hpp"
#include "6-resources/fs/descriptor.hpp"
#include "6-resources/process/child.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PROCESS ------------------------------------------------------------

	namespace process {


		// -- GATHER ---------------------------------------------------------

		namespace impl {

			inline constexpr ca::usz FIRST_READ = 4096U;

			/* @DOC One read of from, which has something to say, at the end of into; closes from at
			   the end of the stream. */
			template <ca::is_allocator A>
			[[nodiscard]] auto read_some(ca::fs::descriptor& from, ca::basic_str<char, A>& into) noexcept -> ca::result<void> {

				const ca::usz size = into.size();
				if (into.capacity() - size < ca::process::impl::FIRST_READ / 2U) {
					ca::usz wanted = ca::process::impl::FIRST_READ;
					if (size >= wanted && ca::mul_overflow(wanted, size, 2U)) [[unlikely]]
						return ca::failure{ca::errc::out_of_memory};
					auto grown = into.reserve(wanted);
					if (!grown) [[unlikely]]
						return grown;
				}
				const auto got = ca::sys::read(from.native(), ca::span<char>{into.data() + size, into.capacity() - size});
				if (!got) [[unlikely]]
					return got.propagate();
				if (*got == 0U)
					return from.cleanup();
				into.set_size(size + *got);
				return ca::result<void>{};
			}

			/* @DOC One write of what is left to to, nonblocking; closes it once all is written or the
			   reader is gone, which is no error: a program may ignore its input. */
			[[nodiscard]] inline auto write_some(ca::fs::descriptor& to, ca::span<const ca::byte>& left) noexcept -> ca::result<void> {

				if (!left.empty()) {
					const auto written = ca::sys::write_no_signal(to.native(), left);
					if (written)
						left = left.without_prefix(*written);
					else if (written.error() == ca::errc::broken_pipe)
						left = {};
					else if (written.error() != ca::errc::try_again) [[unlikely]]
						return written.propagate();
				}
				return left.empty() ? to.cleanup() : ca::result<void>{};
			}

			/* @DOC Writes input to child's in() and reads its out() and err() into out and err, each
			   as it is ready, until all three are closed. */
			template <ca::is_allocator A>
			[[nodiscard]] auto gather(ca::process::child& child, ca::span<const ca::byte> input, ca::basic_str<char, A>& out, ca::basic_str<char, A>& err) noexcept -> ca::result<void> {

				if (child.in().is_open()) {
					auto set = child.in().set(ca::fs::nonblock);
					if (!set) [[unlikely]]
						return set;
					auto begun = ca::process::impl::write_some(child.in(), input);
					if (!begun) [[unlikely]]
						return begun;
				}
				while (child.in().is_open() || child.out().is_open() || child.err().is_open()) {
					ca::sys::poll_entry entries[3]{
						{child.in().native(), ca::sys::poll_events::writable},
						{child.out().native(), ca::sys::poll_events::readable},
						{child.err().native(), ca::sys::poll_events::readable},
					};
					const auto ready = ca::sys::poll(entries, -1);
					if (!ready) {
						if (ready.error() == ca::errc::interrupted)
							continue;
						return ready.propagate();
					}
					if (entries[0].reported() != 0) {
						auto written = ca::process::impl::write_some(child.in(), input);
						if (!written) [[unlikely]]
							return written;
					}
					if (entries[1].reported() != 0) {
						auto got = ca::process::impl::read_some(child.out(), out);
						if (!got) [[unlikely]]
							return got;
					}
					if (entries[2].reported() != 0) {
						auto got = ca::process::impl::read_some(child.err(), err);
						if (!got) [[unlikely]]
							return got;
					}
				}
				return ca::result<void>{};
			}

		} // namespace impl

	} // namespace process

} // namespace ca

#endif // ca_resources_process_impl_gather_hpp
