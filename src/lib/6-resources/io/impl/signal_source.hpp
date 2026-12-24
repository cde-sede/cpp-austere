#ifndef ca_resources_io_impl_signal_source_hpp
#define ca_resources_io_impl_signal_source_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/process/signal_info.hpp"
#include "3-system/process/signal_set.hpp"
#include "6-resources/io/impl/watch_node.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		class reactor;


		// -- SIGNAL SOURCE --------------------------------------------------

		namespace impl {

			/* @DOC What ca::io::signal_watcher<Self> is without Self: a signalfd watched by a reactor,
			   and the signals it blocked. */
			class signal_source : public ca::io::impl::watch_node { // final: ignore


				private:

					// -- private types --------------------------------------

					using self = ca::io::impl::signal_source;


					// -- private members ------------------------------------

					ca::io::reactor* _owner;
					int _signals;
					ca::sys::signal_set _blocked;


				protected:

					// -- protected lifecycle --------------------------------

					explicit signal_source(const dispatch_type dispatch) noexcept
					: ca::io::impl::watch_node{dispatch}, _owner{nullptr}, _signals{-1}, _blocked{} {
					}


				public:

					// -- public lifecycle -----------------------------------

					signal_source(const self&) = delete;


					// -- assignment operators -------------------------------

					auto operator=(const self&) -> self& = delete;


					// -- accessors ------------------------------------------

					/* @DOC Whether start() took its signals and cleanup() has not given them back. */
					[[nodiscard]] constexpr auto is_live(void) const noexcept -> bool {
						return _signals != -1;
					}

					/* @DOC The signals start() blocked, those the thread did not block before. */
					[[nodiscard]] constexpr auto blocked(void) const noexcept -> const ca::sys::signal_set& {
						return _blocked;
					}


					// -- methods --------------------------------------------

					/* @DOC Blocks the signals of set in the calling thread, r's, and has r call
					   on_signal for each that comes. All or nothing. errc::busy when live;
					   errc::invalid_argument for an empty set, or one with a signal that cannot be
					   blocked (kill, stop, and 32 and 33, libc's own); errc::not_supported off
					   Linux. */
					[[nodiscard]] auto start(ca::io::reactor& r, const ca::sys::signal_set& set) noexcept -> ca::result<void>;

					/* @DOC Stops watching, closes the descriptor and unblocks blocked(), in the thread
					   that called start(). Not live after, even on failure; returns the first one. A
					   signal still pending is then delivered as any other: to its handler, or by its
					   default action, which may end the process. One not live succeeds. */
					[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void>;


				protected:

					// -- protected methods ----------------------------------

					[[nodiscard]] auto _take(void) const noexcept -> ca::result<ca::sys::signal_info>;

			}; // class signal_source

		} // namespace impl

	} // namespace io

} // namespace ca

#endif // ca_resources_io_impl_signal_source_hpp
