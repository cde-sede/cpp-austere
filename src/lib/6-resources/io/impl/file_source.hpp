#ifndef ca_resources_io_impl_file_source_hpp
#define ca_resources_io_impl_file_source_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "3-system/file/inotify_events.hpp"
#include "6-resources/io/impl/watch_node.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		class reactor;


		// -- FILE SOURCE ----------------------------------------------------

		namespace impl {

			/* @DOC What ca::io::file_watcher<Self> is without Self: an inotify descriptor watched by a
			   reactor. */
			class file_source : public ca::io::impl::watch_node { // final: ignore


				private:

					// -- private types --------------------------------------

					using self = ca::io::impl::file_source;


					// -- private members ------------------------------------

					ca::io::reactor* _owner;
					int _files;
					bool* _ended;


				protected:

					// -- protected lifecycle --------------------------------

					explicit file_source(const dispatch_type dispatch) noexcept
					: ca::io::impl::watch_node{dispatch}, _owner{nullptr}, _files{-1}, _ended{nullptr} {
					}


				public:

					// -- public lifecycle -----------------------------------

					file_source(const self&) = delete;


					// -- assignment operators -------------------------------

					auto operator=(const self&) -> self& = delete;


					// -- accessors ------------------------------------------

					/* @DOC Whether start() opened it and cleanup() has not closed it. */
					[[nodiscard]] constexpr auto is_live(void) const noexcept -> bool {
						return _files != -1;
					}


					// -- methods --------------------------------------------

					/* @DOC Opens an inotify descriptor r watches; add() then gives it files. errc::busy
					   when live, errc::too_many_files past the user's limit, errc::not_supported off
					   Linux. */
					[[nodiscard]] auto start(ca::io::reactor& r) noexcept -> ca::result<void>;

					/* @DOC Watches path for events (sys::file_events bits): a file, or a directory and
					   its entries, not its subdirectories' own. Returns the watch's number, which its
					   events carry. A file already watched gets the new events under the same number.
					   errc::bad_descriptor when not live, errc::no_space past the user's limit of
					   watches. */
					[[nodiscard]] auto add(const char* path, ca::u32 events) noexcept -> ca::result<int>;

					/* @DOC Ends watch. Events queued before still come, then on_ignored.
					   errc::invalid_argument for a watch already gone. */
					[[nodiscard]] auto remove(int watch) noexcept -> ca::result<void>;

					/* @DOC Closes the descriptor, ending every watch: no handler is called after, even
					   for events already read. Not live after, even on failure. One not live
					   succeeds. */
					[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void>;


				protected:

					// -- protected methods ----------------------------------

					/* @DOC cleanup() sets *ended from now on (nullptr: nothing), so a loop over events
					   knows, without touching a handler that may be gone, that it must stop. */
					auto _guard(bool* ended) noexcept -> void;

					[[nodiscard]] auto _take(ca::span<ca::byte> buffer) const noexcept -> ca::result<ca::sys::inotify_events>;

			}; // class file_source

		} // namespace impl

	} // namespace io

} // namespace ca

#endif // ca_resources_io_impl_file_source_hpp
