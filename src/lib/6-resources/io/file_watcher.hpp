#ifndef ca_resources_io_file_watcher_hpp
#define ca_resources_io_file_watcher_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/file_events.hpp"
#include "3-system/file/inotify_event.hpp"
#include "6-resources/io/impl/file_source.hpp"
#include "6-resources/io/impl/has_on_error.hpp"
#include "6-resources/io/reactor.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		// -- FILE WATCHER ---------------------------------------------------

		namespace impl {

			template <typename Self>
			concept has_on_overflow = requires (Self& self, ca::io::reactor& r) { self.on_overflow(r); };

			template <typename Self>
			concept has_on_ignored = requires (Self& self, ca::io::reactor& r) { self.on_ignored(r, 0); };

		} // namespace impl


		/* @DOC Base of a handler of file changes, Self deriving from file_watcher<Self>: start(r),
		   then add(path, events) for each file or directory. Self has, public:
		   - on_change(ca::io::reactor&, const ca::sys::inotify_event&), called for each event, in
		     the order they happened. Its name is valid during the call.
		   - on_overflow(reactor&), required: the kernel's queue filled (16384 events by default)
		     and events were lost; whatever Self knows of the files must be read again.
		   - on_ignored(reactor&, int watch), optional: watch is gone, because it was removed, its
		     file deleted, its file system unmounted, or it was watched once. Nothing comes
		     through it any more; a file replaced by a rename needs a new add().
		   - on_error(reactor&, ca::error), optional: reading failed, the reactor stopped watching.
		   Identical events in a row may be merged by the kernel. Any handler may cleanup() and
		   destroy Self. Up to 4 KiB of events are read a round. Not movable: the reactor knows its
		   address. */
		template <typename Self> // final: ignore
		class file_watcher : public ca::io::impl::file_source {


			private:

				// -- private types ------------------------------------------

				using self = ca::io::file_watcher<Self>;


				// -- private constants --------------------------------------

				static constexpr ca::usz BUFFER = 4096U;


			public:

				// -- public lifecycle ---------------------------------------

				file_watcher(void) noexcept
				: ca::io::impl::file_source{&self::_dispatch_to} {
				}


			private:

				// -- private methods ----------------------------------------

				static auto _dispatch_to(ca::io::impl::watch_node& node, ca::io::reactor& r, const ca::u32) noexcept -> void {

					static_assert(ca::io::impl::has_on_overflow<Self>, "a file_watcher has on_overflow(reactor&): events were lost");
					self& source = static_cast<self&>(node);
					Self& handler = static_cast<Self&>(source);
					ca::byte buffer[BUFFER];
					auto taken = source._take(buffer);
					if (!taken) {
						if (taken.error() == ca::errc::try_again)
							return;
						static_cast<void>(r.unwatch(source));
						if constexpr (ca::io::impl::has_on_error<Self>)
							handler.on_error(r, taken.error());
						return;
					}
					bool ended = false;
					source._guard(&ended);
					while (!ended) {
						const auto event = taken->next();
						if (!event) {
							source._guard(nullptr);
							return;
						}
						if (event->has(ca::sys::file_events::overflowed))
							handler.on_overflow(r);
						else if (!event->has(ca::sys::file_events::ignored))
							handler.on_change(r, *event);
						else if constexpr (ca::io::impl::has_on_ignored<Self>)
							handler.on_ignored(r, event->watch());
					}
				}

		}; // class file_watcher

	} // namespace io

} // namespace ca

#endif // ca_resources_io_file_watcher_hpp
