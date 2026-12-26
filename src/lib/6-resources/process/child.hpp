#ifndef ca_resources_process_child_hpp
#define ca_resources_process_child_hpp

#include "1-primitives/integers/i32.hpp"
#include "1-primitives/integers/u8.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/wait_status.hpp"
#include "6-resources/fs/descriptor.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PROCESS ------------------------------------------------------------

	namespace process {


		// -- CHILD ----------------------------------------------------------

		namespace impl {

			struct launch;

			class child_access;

			enum class child_state : ca::u8 {
				absent,
				running,
				reaped,
				lost,
			};

		} // namespace impl


		/* @DOC A child process command::spawn started: its id, our ends of its piped streams, and a
		   descriptor telling when it ends. wait() or try_wait() reaps it and remembers its status;
		   cleanup() releases the rest. An object dropped without either leaves a zombie until this
		   process ends, as every ca owner leaks what is not cleaned up. Move-only. */
		class child final {


			private:

				// -- friends ------------------------------------------------

				friend class ca::process::impl::child_access;


				// -- private types ------------------------------------------

				using self = ca::process::child;


				// -- private members ----------------------------------------

				ca::i32 _id;
				ca::process::impl::child_state _state;
				ca::sys::wait_status _status;
				ca::fs::descriptor _in;
				ca::fs::descriptor _out;
				ca::fs::descriptor _err;
				ca::fs::descriptor _exit;


				// -- private lifecycle --------------------------------------

				child(ca::i32 id, ca::fs::descriptor&& in, ca::fs::descriptor&& out, ca::fs::descriptor&& err, ca::fs::descriptor&& exit) noexcept;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC Not live: what moving, cleanup() and detach() leave. */
				child(void) noexcept;

				child(const self&) = delete;

				child(self&& other) noexcept;


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				/* @DOC Takes other's child. Traps when this one is live: cleanup() first. */
				auto operator=(self&& other) noexcept -> self&;


				// -- accessors ----------------------------------------------

				/* @DOC Whether it holds a child, ended or not. */
				[[nodiscard]] constexpr auto is_live(void) const noexcept -> bool {
					return _state != ca::process::impl::child_state::absent;
				}

				/* @DOC The process id, another process's perhaps once the child is reaped. */
				[[nodiscard]] constexpr auto id(void) const noexcept -> ca::i32 {
					return _id;
				}

				/* @DOC Our end of the child's standard input, to write to when it was piped, not open
				   otherwise. cleanup() on it is the end of the child's input. Writing once the child
				   stopped reading raises SIGPIPE, except through sys::write_no_signal. */
				[[nodiscard]] constexpr auto in(void) noexcept -> ca::fs::descriptor& {
					return _in;
				}

				/* @DOC Our end of the child's standard output, to read from when it was piped, not open
				   otherwise. */
				[[nodiscard]] constexpr auto out(void) noexcept -> ca::fs::descriptor& {
					return _out;
				}

				/* @DOC out(), for the standard error. Reading one to its end while the child fills the
				   other blocks both: poll them, or let command::output do it. */
				[[nodiscard]] constexpr auto err(void) noexcept -> ca::fs::descriptor& {
					return _err;
				}


				// -- methods ------------------------------------------------

				/* @DOC A descriptor that is readable once the child has ended (poll, epoll, any
				   ca::io::watcher), then stays so: call wait(), which does not block then. It stays
				   ours, valid until cleanup(): never read it, unwatch it first. The sys::pidfd_open
				   error when there is none, errc::not_supported off Linux and Windows. */
				[[nodiscard]] auto exit_descriptor(void) noexcept -> ca::result<int>;

				/* @DOC Closes in(), so that a child reading to the end of its input gets there, then
				   waits for the child to end and reaps it. The same status again once reaped. A child
				   writing more than a pipe holds to a piped stream nobody reads never ends.
				   errc::no_child when not live, or when something else reaped it (a waitpid(-1), an
				   ignored SIGCHLD): the status is lost. */
				[[nodiscard]] auto wait(void) noexcept -> ca::result<ca::sys::wait_status>;

				/* @DOC wait() without blocking nor closing in(): nothing while the child runs. */
				[[nodiscard]] auto try_wait(void) noexcept -> ca::result<ca::optional<ca::sys::wait_status>>;

				/* @DOC Sends signal (see sys::signals) to the child, by default the one that ends it for
				   certain; wait() is still to be called. Never reaches another process:
				   errc::no_process once reaped. A child ended and not reaped takes it silently. */
				[[nodiscard]] auto kill(int signal = ca::sys::signals::kill) noexcept -> ca::result<void>;

				/* @DOC Gives the child up while it runs: closes our descriptors and returns its id, for
				   the caller to reap (sys::waitpid), or to leave to init when this process ends
				   first. Not live after, even on failure to close. errc::no_child, nothing done, when
				   it is reaped already or not live. */
				[[nodiscard]] auto detach(void) noexcept -> ca::result<ca::i32>;

				/* @DOC Reaps the child if it has ended and closes every descriptor: not live after.
				   errc::busy, nothing released, while it still runs: it is neither killed nor left
				   behind unsaid. Choose between wait(), kill() then wait(), and detach(). One not
				   live succeeds. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void>;


			private:

				// -- private methods ----------------------------------------

				[[nodiscard]] auto _close(void) noexcept -> ca::result<void>;

		}; // class child

	} // namespace process

} // namespace ca

#endif // ca_resources_process_child_hpp
