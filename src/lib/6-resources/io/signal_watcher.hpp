#ifndef ca_resources_io_signal_watcher_hpp
#define ca_resources_io_signal_watcher_hpp

#include "1-primitives/integers/u32.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/process/signal_info.hpp"
#include "6-resources/io/impl/has_on_error.hpp"
#include "6-resources/io/impl/signal_source.hpp"
#include "6-resources/io/reactor.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		// -- SIGNAL WATCHER -------------------------------------------------

		/* @DOC Base of a signal handler run by a reactor, Self deriving from signal_watcher<Self>:
		   start(r, set) blocks the signals of set and the reactor calls Self's public
		   on_signal(ca::io::reactor&, const ca::sys::signal_info&) for each, as an ordinary
		   function, free of what a signal handler may not do. cleanup() gives the signals back.
		   - Blocked signals are per thread, and a new thread starts with its creator's: start()
		     before starting threads, or a signal sent to the process reaches one that does not
		     block it, by its handler or default action.
		   - A process started meanwhile (spawn, fork then exec) inherits the blocked signals too,
		     and would ignore terminate unless it unblocks them; ca::process::command starts its
		     children with none blocked.
		   - The kernel keeps one pending instance of each standard signal: several sent close
		     together may call on_signal once. After signals::child, reap in a loop.
		   - on_signal may cleanup() and destroy Self. Should reading fail, the reactor stops
		     watching and Self's on_error(reactor&, ca::error) is called when it has one.
		   Not movable: the reactor knows its address. */
		template <typename Self> // final: ignore
		class signal_watcher : public ca::io::impl::signal_source {


			private:

				// -- private types ------------------------------------------

				using self = ca::io::signal_watcher<Self>;


			public:

				// -- public lifecycle ---------------------------------------

				signal_watcher(void) noexcept
				: ca::io::impl::signal_source{&self::_dispatch_to} {
				}


			private:

				// -- private methods ----------------------------------------

				static auto _dispatch_to(ca::io::impl::watch_node& node, ca::io::reactor& r, const ca::u32) noexcept -> void {

					self& source = static_cast<self&>(node);
					Self& handler = static_cast<Self&>(source);
					const auto taken = source._take();
					if (taken) {
						handler.on_signal(r, *taken);
						return;
					}
					if (taken.error() == ca::errc::try_again)
						return;
					static_cast<void>(r.unwatch(source));
					if constexpr (ca::io::impl::has_on_error<Self>)
						handler.on_error(r, taken.error());
				}

		}; // class signal_watcher

	} // namespace io

} // namespace ca

#endif // ca_resources_io_signal_watcher_hpp
