/* @DOC A program to run as a child process: program, arguments, environment, directory, process
   group and standard streams.

   Performance:
   - Layout: three arrays of strings and two strings; arguments shorter than a string's inline
     capacity (23 bytes) allocate nothing but their slot.
   - spawn: one array of pointers for the arguments, one for the environment when it is changed
     (names compared against each change, O(variables * changes)), then posix_spawn, which does
     not copy the address space: its cost is the kernel's, whatever this process holds. Two
     syscalls per piped stream before it, one for the exit descriptor after.
   - output: one poll per round, then one read or write per ready stream, straight into the
     result's buffers, which double as they fill (each byte copied O(1) times amortized). */
#ifndef ca_resources_process_basic_command_hpp
#define ca_resources_process_basic_command_hpp

#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/environment/environ.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/process/signal_set.hpp"
#include "3-system/process/spawn_options.hpp"
#include "3-system/trace/context.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/string/basic_str.hpp"
#include "6-resources/process/basic_output.hpp"
#include "6-resources/process/child.hpp"
#include "6-resources/process/impl/gather.hpp"
#include "6-resources/process/impl/launch.hpp"
#include "6-resources/process/stdio.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PROCESS ------------------------------------------------------------

	namespace process {


		// -- BASIC COMMAND --------------------------------------------------

		/* @DOC How to run a program as a child process, started as many times as wanted by spawn()
		   or output(). No shell is involved: each argument reaches the program as given, whatever
		   it contains. Texts are copied, into memory from A; one with a NUL inside is
		   errc::invalid_argument. make(program) then cleanup(). */
		template <ca::is_allocator A = ca::heap>
		class basic_command final {


			private:

				// -- private types ------------------------------------------

				using self = ca::process::basic_command<A>;

				using string = ca::basic_str<char, A>;


			public:

				// -- public types -------------------------------------------

				using allocator_type = A;
				using output_type    = ca::process::basic_output<A>;

				/* @DOC The same command over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::process::basic_command<B>;


			private:

				// -- private members ----------------------------------------

				ca::dynamic_array<string, A> _arguments;
				ca::dynamic_array<string, A> _changes;
				string _directory;
				ca::sys::spawn_options _options;
				ca::process::stdio _streams[3];
				bool _clears_environment;


				// -- private lifecycle --------------------------------------

				explicit basic_command(const A& allocator) noexcept
				: _arguments{allocator}, _changes{allocator}, _directory{allocator}, _options{}, _streams{}, _clears_environment{false} {
					_options.set_signal_mask(ca::sys::signal_set{});
				}


			public:

				// -- public lifecycle ---------------------------------------

				basic_command(const self&) = delete;

				basic_command(self&& other) noexcept = default;

				/* @DOC Runs program, its only argument so far its own name. Without a '/' it is looked
				   up in this process's PATH when started, whatever the child's environment says;
				   relative with one, it is found from the child's directory. */
				[[nodiscard]] static auto make_in(const A& allocator, const ca::sv::str program) noexcept -> ca::result<self> {

					self command{allocator};
					auto added = command.arg(program);
					if (!added) [[unlikely]] {
						static_cast<void>(command.cleanup());
						return added.propagate();
					}
					return command;
				}

				[[nodiscard]] static auto make(const ca::sv::str program) noexcept -> ca::result<self> requires ca::is_stateless_allocator<A> {
					return self::make_in(A{}, program);
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&& other) noexcept -> self& = default;


				// -- arguments ----------------------------------------------

				/* @DOC Adds one argument. */
				[[nodiscard]] auto arg(const ca::sv::str text) noexcept -> ca::result<void> {
					return self::_append(_arguments, text);
				}

				/* @DOC Adds every one of texts, or none on failure: `args({"-l", path})`. */
				[[nodiscard]] auto args(const ca::borrowed_slice<const ca::sv::str> texts) noexcept -> ca::result<void> {

					const ca::usz size = _arguments.size();
					for (const ca::sv::str text : texts) {
						auto added = this->arg(text);
						if (!added) [[unlikely]] {
							while (_arguments.size() > size) {
								auto dropped = _arguments.pop();
								if (dropped)
									static_cast<void>(dropped->cleanup());
							}
							return added;
						}
					}
					return ca::result<void>{};
				}


				// -- environment --------------------------------------------

				/* @DOC The child sees variable name as value, over this process's or an earlier one.
				   Without any change the child gets this process's environment as it is when started.
				   errc::invalid_argument for a name empty or with a '='. */
				[[nodiscard]] auto set_env(const ca::sv::str name, const ca::sv::str value) noexcept -> ca::result<void> {

					if (!self::_is_name(name) || value.contains('\0')) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					string entry{_arguments.allocator()};
					auto built = entry.reserve(name.size() + 1U + value.size());
					if (!built) [[unlikely]]
						return built;
					static_cast<void>(entry.append(name));
					static_cast<void>(entry.push('='));
					static_cast<void>(entry.append(value));
					return this->_change(name, ca::move(entry));
				}

				/* @DOC The child does not see variable name. */
				[[nodiscard]] auto unset_env(const ca::sv::str name) noexcept -> ca::result<void> {

					if (!self::_is_name(name)) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					auto entry = string::make_in(_arguments.allocator(), name);
					if (!entry) [[unlikely]]
						return entry.propagate();
					return this->_change(name, ca::move(*entry));
				}

				/* @DOC The child sees only the variables set after this. */
				[[nodiscard]] auto clear_env(void) noexcept -> ca::result<void> {

					_clears_environment = true;
					return _changes.clear();
				}


				// -- settings -----------------------------------------------

				/* @DOC The child starts in directory, this process's when empty. */
				[[nodiscard]] auto set_directory(const ca::sv::str directory) noexcept -> ca::result<void> {

					if (directory.contains('\0')) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					return _directory.assign(directory);
				}

				/* @DOC The child joins process group group, 0 for a new one it leads: sys::kill(-id,
				   signal) then reaches it and what it starts, and the terminal's interrupt does
				   not. */
				auto set_process_group(const ca::i32 group) noexcept -> self& {

					_options.set_process_group(group);
					return *this;
				}

				/* @DOC The signals the child starts with blocked. None by default, not even those this
				   thread blocks to take them itself. Signals this process ignores stay ignored. */
				auto set_signal_mask(const ca::sys::signal_set& mask) noexcept -> self& {

					_options.set_signal_mask(mask);
					return *this;
				}

				/* @DOC Where the child's standard input comes from. */
				auto set_in(const ca::process::stdio source) noexcept -> self& {

					_streams[0] = source;
					return *this;
				}

				/* @DOC Where the child's standard output goes. */
				auto set_out(const ca::process::stdio target) noexcept -> self& {

					_streams[1] = target;
					return *this;
				}

				/* @DOC Where the child's standard error goes. */
				auto set_err(const ca::process::stdio target) noexcept -> self& {

					_streams[2] = target;
					return *this;
				}


				// -- running ------------------------------------------------

				/* @DOC Starts the program and returns at once, the streams not chosen inherited. Fails,
				   leaving no child, when the program cannot be run: errc::no_entry for one not found
				   (or a directory not found), errc::access_denied, ... The child gets no descriptor
				   of ca's, but any other of this process that is not close-on-exec. */
				[[nodiscard]] auto spawn(void) const noexcept -> ca::result<ca::process::child> {
					return this->_start({_streams[0], _streams[1], _streams[2]});
				}

				/* @DOC Runs the program to its end and gathers what it writes to its standard output
				   and error, both piped unless chosen otherwise; its input is empty unless chosen.
				   Ends when the child has ended and nobody holds its streams any more, a process it
				   started included. When gathering fails (no memory), the child is killed and reaped,
				   and the failure returned. A child that fails is no error: see status(). */
				[[nodiscard]] auto output(void) const noexcept -> ca::result<output_type> {
					return this->_gather(_streams[0].value_or(ca::process::stdio::null()), {});
				}

				/* @DOC output(), input written to the child's standard input, whatever set_in chose,
				   while its outputs are read, so sizes do not matter. A child that stops reading
				   early is no error. */
				[[nodiscard]] auto output(const ca::span<const ca::byte> input) const noexcept -> ca::result<output_type> {
					return this->_gather(ca::process::stdio::piped(), input);
				}


				// -- cleanup ------------------------------------------------

				/* @DOC Frees the texts. The children started are not concerned. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					auto arguments = _arguments.cleanup();
					auto changes = _changes.cleanup();
					auto directory = _directory.cleanup();
					if (!arguments) [[unlikely]]
						return arguments;
					return changes ? directory : changes;
				}


			private:

				// -- private methods ----------------------------------------

				[[nodiscard]] static auto _is_name(const ca::sv::str name) noexcept -> bool {
					return !name.empty() && !name.contains('=') && !name.contains('\0');
				}

				[[nodiscard]] static auto _append(ca::dynamic_array<string, A>& texts, const ca::sv::str text) noexcept -> ca::result<void> {

					if (text.contains('\0')) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					auto copy = string::make_in(texts.allocator(), text);
					if (!copy) [[unlikely]]
						return copy.propagate();
					auto added = texts.append(ca::move(*copy));
					if (!added) [[unlikely]]
						static_cast<void>(copy->cleanup());
					return added;
				}

				/* @DOC c as names compare it: Windows does not tell PATH from Path. */
				[[nodiscard]] static constexpr auto _folded(const char c) noexcept -> char {
					return ca_platform(windows) && c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
				}

				/* @DOC Whether entry, "NAME=value" or "NAME" alone, is about variable name. */
				[[nodiscard]] static auto _names(const ca::sv::str entry, const ca::sv::str name) noexcept -> bool {

					if (entry.size() < name.size() || (entry.size() > name.size() && entry[name.size()] != '='))
						return false;
					for (ca::usz i = 0U; i < name.size(); ++i) {
						if (self::_folded(entry[i]) != self::_folded(name[i]))
							return false;
					}
					return true;
				}

				[[nodiscard]] auto _change(const ca::sv::str name, string&& entry) noexcept -> ca::result<void> {

					for (string& change : _changes) {
						if (self::_names(change, name)) {
							auto freed = change.cleanup();
							change = ca::move(entry);
							return freed;
						}
					}
					auto added = _changes.append(ca::move(entry));
					if (!added) [[unlikely]]
						static_cast<void>(entry.cleanup());
					return added;
				}

				[[nodiscard]] auto _is_changed(const ca::sv::str entry) const noexcept -> bool {

					for (const string& change : _changes) {
						const ca::sv::str name = change.view().partition("=").before();
						if (self::_names(entry, name))
							return true;
					}
					return false;
				}

				[[nodiscard]] auto _list_environment(ca::dynamic_array<char*, A>& list) const noexcept -> ca::result<void> {

					if (!_clears_environment) {
						for (char* const* at = ca::sys::environ(); at != nullptr && *at != nullptr; ++at) {
							if (this->_is_changed(*at))
								continue;
							auto added = list.append(*at);
							if (!added) [[unlikely]]
								return added;
						}
					}
					for (const string& change : _changes) {
						if (!change.contains('='))
							continue;
						auto added = list.append(const_cast<char*>(change.c_str()));
						if (!added) [[unlikely]]
							return added;
					}
					return list.append(nullptr);
				}

				[[nodiscard]] auto _list_arguments(ca::dynamic_array<char*, A>& list) const noexcept -> ca::result<void> {

					auto reserved = list.reserve(_arguments.size() + 1U);
					if (!reserved) [[unlikely]]
						return reserved;
					for (const string& argument : _arguments)
						static_cast<void>(list.append(const_cast<char*>(argument.c_str())));
					return list.append(nullptr);
				}

				[[nodiscard]] auto _start(const ca::process::stdio (&streams)[3]) const noexcept -> ca::result<ca::process::child> {

					if (_arguments.empty()) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					const bool changes = _clears_environment || !_changes.empty();
					ca::dynamic_array<char*, A> arguments{_arguments.allocator()};
					ca::dynamic_array<char*, A> environment{_arguments.allocator()};
					auto listed = this->_list_arguments(arguments);
					if (listed && changes)
						listed = this->_list_environment(environment);
					auto child = !listed ? ca::result<ca::process::child>{ca::failure{listed.error()}} : ca::process::impl::start({
						arguments[0], arguments.data(), changes ? environment.data() : nullptr,
						_directory.empty() ? nullptr : _directory.c_str(), _options, {streams[0], streams[1], streams[2]},
					});
					static_cast<void>(arguments.cleanup());
					static_cast<void>(environment.cleanup());
					return child;
				}

				[[nodiscard]] auto _gather(const ca::process::stdio source, const ca::span<const ca::byte> input) const noexcept -> ca::result<output_type> {

					constexpr ca::process::stdio piped = ca::process::stdio::piped();
					auto child = this->_start({source, _streams[1].value_or(piped), _streams[2].value_or(piped)});
					if (!child) [[unlikely]]
						return child.propagate();
					string out{_arguments.allocator()};
					string err{_arguments.allocator()};
					const auto gathered = ca::process::impl::gather(*child, input, out, err);
					if (!gathered) [[unlikely]] {
						static_cast<void>(child->kill());
						static_cast<void>(child->out().cleanup());
						static_cast<void>(child->err().cleanup());
					}
					const auto status = child->wait();
					const auto released = child->cleanup();
					if (gathered && status && released) [[likely]]
						return output_type{*status, ca::move(out), ca::move(err)};
					static_cast<void>(out.cleanup());
					static_cast<void>(err.cleanup());
					const ca::error error = !gathered ? gathered.error() : !status ? status.error() : released.error();
					return ca::trace::context(error, "gathering the output of a child process");
				}

		}; // class basic_command

	} // namespace process

} // namespace ca

#endif // ca_resources_process_basic_command_hpp
