#ifndef ca_resources_process_stdio_hpp
#define ca_resources_process_stdio_hpp

#include "1-primitives/integers/u8.hpp"
#include "6-resources/fs/descriptor.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PROCESS ------------------------------------------------------------

	/* @DOC Programs run as child processes: ca::process::command describes one, ca::process::child
	   is one started. */
	namespace process {


		// -- STDIO ----------------------------------------------------------

		namespace impl {

			enum class stdio_kind : ca::u8 {
				unset,
				inherit,
				null,
				piped,
				given,
			};

		} // namespace impl


		/* @DOC What one of a child's standard streams is: ours (inherit), /dev/null (null), a new pipe
		   whose other end the child object holds (piped), or a descriptor of ours (from). A plain
		   value, owning nothing. */
		class stdio final {


			private:

				// -- private types ------------------------------------------

				using self = ca::process::stdio;


				// -- private members ----------------------------------------

				ca::process::impl::stdio_kind _kind;
				int _fd;


				// -- private lifecycle --------------------------------------

				constexpr stdio(const ca::process::impl::stdio_kind kind, const int fd) noexcept
				: _kind{kind}, _fd{fd} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC Not chosen: inherit for command::spawn; for command::output, null as the input
				   and piped as the outputs. */
				constexpr stdio(void) noexcept
				: self{ca::process::impl::stdio_kind::unset, -1} {
				}

				/* @DOC The stream of the same number of this process, closed if it is closed here. */
				[[nodiscard]] static constexpr auto inherit(void) noexcept -> self {
					return self{ca::process::impl::stdio_kind::inherit, -1};
				}

				/* @DOC /dev/null: reads as empty, swallows what is written. */
				[[nodiscard]] static constexpr auto null(void) noexcept -> self {
					return self{ca::process::impl::stdio_kind::null, -1};
				}

				/* @DOC One end of a new pipe; the other is child::in(), out() or err(). */
				[[nodiscard]] static constexpr auto piped(void) noexcept -> self {
					return self{ca::process::impl::stdio_kind::piped, -1};
				}

				/* @DOC A duplicate of fd, which stays the caller's and stays open until the spawn: a
				   file, another child's pipe end, or 1 to send errors where this process's output
				   goes. */
				[[nodiscard]] static constexpr auto from(const int fd) noexcept -> self {
					return self{ca::process::impl::stdio_kind::given, fd};
				}

				[[nodiscard]] static constexpr auto from(const ca::fs::descriptor& descriptor) noexcept -> self {
					return self::from(descriptor.native());
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto kind(void) const noexcept -> ca::process::impl::stdio_kind {
					return _kind;
				}

				/* @DOC The descriptor given to from, -1 for the others. */
				[[nodiscard]] constexpr auto fd(void) const noexcept -> int {
					return _fd;
				}

				/* @DOC This, or fallback when not chosen. */
				[[nodiscard]] constexpr auto value_or(const self fallback) const noexcept -> self {
					return _kind == ca::process::impl::stdio_kind::unset ? fallback : *this;
				}

		}; // class stdio

	} // namespace process

} // namespace ca

#endif // ca_resources_process_stdio_hpp
