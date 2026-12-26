#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/environment/getenv.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/impl/handle_of.hpp"
#include "3-system/file/impl/native_descriptor.hpp"
#include "3-system/io/impl/pipe_end.hpp"
#include "3-system/memory/free.hpp"
#include "3-system/memory/mallocarray.hpp"
#include "3-system/memory/reallocarray.hpp"
#include "3-system/process/impl/child_table.hpp"
#include "3-system/process/impl/start_child.hpp"
#include "3-system/process/spawn_actions.hpp"

/* The Windows version of posix_spawn: CreateProcessW, given a quoted command line, a sorted
   environment block, and the three standard streams as the only handles to inherit. */
#if ca_platform(windows)

#include "3-system/error/impl/windows_error.hpp"

#include <errno.h>
#include <windows.h>

namespace ca {


	namespace sys {


		namespace impl {

			/* @DOC What spawn_actions points at: for each standard stream of the child, the descriptor
			   of this process it copies, -1 for none. */
			struct spawn_changes final {
					using self = ca::sys::impl::spawn_changes;
					const char* _directory;
					int _streams[3];
			}; // struct spawn_changes

			struct spawn_actions_layout final {
					using self = ca::sys::impl::spawn_actions_layout;
					static_assert(sizeof(ca::sys::spawn_actions::_storage) == sizeof(ca::sys::impl::spawn_changes*));

					/* @DOC What actions ask for; null when they are not live. */
					[[nodiscard]] static auto changes_of(const ca::sys::spawn_actions& actions) noexcept -> const ca::sys::impl::spawn_changes* {

						ca::sys::impl::spawn_changes* found = nullptr;
						if (actions._live)
							ca::copy_bytes(&found, actions._storage, sizeof(found));
						return found;
					}
			}; // struct spawn_actions_layout

			/* @DOC UTF-16 that grows; _failed once memory ran out or a text was not UTF-8. */
			struct wide_text final {
					using self = ca::sys::impl::wide_text;
					wchar_t* _data;
					ca::usz _size;
					ca::usz _capacity;
					ca::error _failed;
			}; // struct wide_text

		} // namespace impl

	} // namespace sys

} // namespace ca

  using changes = ca::sys::impl::spawn_changes; // ns-leak: ignore
using wide_text = ca::sys::impl::wide_text; // ns-leak: ignore

/* What a command line can hold, its end included. */
static constexpr ca::usz LONGEST = 32768U;

static constexpr ca::error NONE{0};

[[nodiscard]] static auto failed(const ca::error error) noexcept -> ca::failure<ca::error> {

	ca::sys::set_last_error(error);
	return ca::failure{error};
}


// -- ACTIONS ----------------------------------------------------------------

[[nodiscard]] static auto changes_in(const ca::byte* const storage) noexcept -> changes* {

	changes* found = nullptr;
	ca::copy_bytes(&found, storage, sizeof(found));
	return found;
}

[[nodiscard]] auto ca::sys::spawn_actions::make(void) noexcept -> ca::result<self> {

	const auto block = ca::sys::mallocarray(1U, sizeof(changes));
	if (!block) [[unlikely]]
		return block.propagate();
	changes* const made = static_cast<changes*>(*block);
	*made = changes{nullptr, {0, 1, 2}};
	self actions{};
	ca::copy_bytes(actions._storage, &made, sizeof(made));
	actions._live = true;
	return actions;
}

/* Only the standard streams have a number in another process. */
[[nodiscard]] auto ca::sys::spawn_actions::add_dup2(const int from, const int to) noexcept -> ca::result<void> {

	if (!_live) [[unlikely]]
		return failed(ca::errc::invalid_argument);
	if (from < 0 || to < 0) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	if (to > 2) [[unlikely]]
		return failed(ca::errc::not_supported);
	changes& c = *changes_in(_storage);
	c._streams[to] = from < 3 ? c._streams[from] : from;
	return ca::result<void>{};
}

[[nodiscard]] auto ca::sys::spawn_actions::add_close(const int fd) noexcept -> ca::result<void> {

	if (!_live) [[unlikely]]
		return failed(ca::errc::invalid_argument);
	if (fd < 0) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	if (fd < 3)
		changes_in(_storage)->_streams[fd] = -1;
	return ca::result<void>{};
}

[[nodiscard]] auto ca::sys::spawn_actions::add_open(int, const char*, int, ca::u32) noexcept -> ca::result<void> {
	return failed(ca::errc::not_supported);
}

[[nodiscard]] auto ca::sys::spawn_actions::add_chdir(const char* const path) noexcept -> ca::result<void> {

	if (!_live) [[unlikely]]
		return failed(ca::errc::invalid_argument);
	changes_in(_storage)->_directory = path;
	return ca::result<void>{};
}

[[nodiscard]] auto ca::sys::spawn_actions::cleanup(void) noexcept -> ca::result<void> {

	if (_live)
		ca::sys::free(changes_in(_storage));
	_live = false;
	return ca::result<void>{};
}


// -- WIDE TEXT --------------------------------------------------------------

[[nodiscard]] static auto make_room(wide_text& t, const ca::usz more) noexcept -> bool {

	if (t._failed != NONE)
		return false;
	if (t._capacity - t._size >= more)
		return true;
	const ca::usz capacity = (t._size + more) * 2U;
	const auto grown = ca::sys::reallocarray(t._data, capacity, sizeof(wchar_t));
	if (!grown) [[unlikely]] {
		t._failed = grown.error();
		return false;
	}
	    t._data = static_cast<wchar_t*>(*grown);
	t._capacity = capacity;
	return true;
}

static auto push(wide_text& t, const wchar_t unit) noexcept -> void {
	if (make_room(t, 1U))
		t._data[t._size++] = unit;
}

/* Adds text, UTF-8, without its end. */
static auto add(wide_text& t, const char* const text) noexcept -> void {

	if (*text == '\0')
		return;
	const int units = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0);
	if (units == 0) [[unlikely]] {
		t._failed = ca::sys::impl::windows_error();
		return;
	}
	if (make_room(t, static_cast<ca::usz>(units))) {
		::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, t._data + t._size, units);
		t._size += static_cast<ca::usz>(units) - 1U;
	}
}

static auto free_text(wide_text& t) noexcept -> void {
	if (t._data != nullptr)
		ca::sys::free(ca::exchange(t._data, nullptr));
}


// -- COMMAND LINE -----------------------------------------------------------

[[nodiscard]] static auto needs_quotes(const char* const argument) noexcept -> bool {

	for (const char* at = argument; *at != '\0'; ++at) {
		if (*at == ' ' || *at == '\t' || *at == '\n' || *at == '\v' || *at == '"')
			return true;
	}
	return *argument == '\0';
}

/* As CommandLineToArgvW and the C runtime read it back: backslashes count double before a quote. */
static auto add_quoted(wide_text& line, const char* const argument) noexcept -> void {

	if (!needs_quotes(argument)) {
		add(line, argument);
		return;
	}
	wide_text raw{nullptr, 0U, 0U, NONE};
	add(raw, argument);
	push(line, L'"');
	ca::usz backslashes = 0U;
	for (ca::usz i = 0U; i < raw._size; ++i) {
		const wchar_t unit = raw._data[i];
		if (unit == L'"') {
			for (ca::usz more = 0U; more <= backslashes; ++more)
				push(line, L'\\');
		}
		backslashes = unit == L'\\' ? backslashes + 1U : 0U;
		push(line, unit);
	}
	for (ca::usz more = 0U; more < backslashes; ++more)
		push(line, L'\\');
	push(line, L'"');
	if (raw._failed != NONE) [[unlikely]]
		line._failed = raw._failed;
	free_text(raw);
}

/* The first is read by other rules, in which a quote cannot be written. */
[[nodiscard]] static auto build_line(wide_text& line, char* const* const arguments) noexcept -> ca::error {

	if (arguments == nullptr || arguments[0] == nullptr) [[unlikely]]
		return ca::errc::invalid_argument;
	for (const char* at = arguments[0]; *at != '\0'; ++at) {
		if (*at == '"') [[unlikely]]
			return ca::errc::invalid_argument;
	}
	push(line, L'"');
	add(line, arguments[0]);
	push(line, L'"');
	for (char* const* at = arguments + 1; *at != nullptr; ++at) {
		push(line, L' ');
		add_quoted(line, *at);
	}
	push(line, L'\0');
	return line._failed == NONE && line._size > LONGEST ? ca::error{E2BIG} : line._failed;
}


// -- ENVIRONMENT ------------------------------------------------------------

[[nodiscard]] static auto name_size(const wchar_t* const entry) noexcept -> int {

	int size = 1;
	while (entry[size] != L'\0' && entry[size] != L'=')
		++size;
	return entry[0] == L'\0' ? 0 : size;
}

[[nodiscard]] static auto comes_after(const wchar_t* const a, const wchar_t* const b) noexcept -> bool {
	return ::CompareStringOrdinal(a, name_size(a), b, name_size(b), TRUE) == CSTR_GREATER_THAN;
}

/* Every "NAME=value" one after the other, in the order of their names, as Windows searches them. */
[[nodiscard]] static auto build_block(wide_text& block, char* const* const environment) noexcept -> ca::error {

	ca::usz count = 0U;
	while (environment[count] != nullptr)
		++count;
	const auto memory = ca::sys::mallocarray(count + 1U, sizeof(ca::usz));
	if (!memory) [[unlikely]]
		return memory.error();
	ca::usz* const starts = static_cast<ca::usz*>(*memory);
	wide_text raw{nullptr, 0U, 0U, NONE};
	for (ca::usz i = 0U; i < count; ++i) {
		starts[i] = raw._size;
		add(raw, environment[i]);
		push(raw, L'\0');
	}
	for (ca::usz i = 1U; i < count && raw._failed == NONE; ++i) {
		const ca::usz moved = starts[i];
		ca::usz at = i;
		for (; at > 0U && comes_after(raw._data + starts[at - 1U], raw._data + moved); --at)
			starts[at] = starts[at - 1U];
		starts[at] = moved;
	}
	for (ca::usz i = 0U; i < count && raw._failed == NONE; ++i) {
		for (const wchar_t* at = raw._data + starts[i]; *at != L'\0'; ++at)
			push(block, *at);
		push(block, L'\0');
	}
	if (count == 0U)
		push(block, L'\0');
	push(block, L'\0');
	const ca::error error = raw._failed != NONE ? raw._failed : block._failed;
	free_text(raw);
	ca::sys::free(starts);
	return error;
}


// -- PROGRAM ----------------------------------------------------------------

[[nodiscard]] static auto is_separator(const wchar_t unit) noexcept -> bool {
	return unit == L'/' || unit == L'\\';
}

[[nodiscard]] static auto is_file(const wchar_t* const path) noexcept -> bool {

	const DWORD attributes = ::GetFileAttributesW(path);
	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0U;
}

/* Ends path and tells whether it is a file as it is or with .exe added, the one a name without an
   extension most likely means tried first. */
[[nodiscard]] static auto finish_path(wide_text& path) noexcept -> bool {

	const ca::usz size = path._size;
	bool has_extension = false;
	for (ca::usz i = 0U; i < size && path._failed == NONE; ++i)
		has_extension = path._data[i] == L'.' || (has_extension && !is_separator(path._data[i]));
	for (int attempt = 0; attempt < 2; ++attempt) {
		path._size = size;
		if (has_extension == (attempt == 1)) {
			for (const wchar_t* at = L".exe"; *at != L'\0'; ++at)
				push(path, *at);
		}
		push(path, L'\0');
		if (path._failed != NONE) [[unlikely]]
			return false;
		if (is_file(path._data))
			return true;
	}
	return false;
}

[[nodiscard]] static auto has_directory(const char* const file) noexcept -> bool {

	for (const char* at = file; *at != '\0'; ++at) {
		if (*at == '/' || *at == '\\' || *at == ':')
			return true;
	}
	return false;
}

[[nodiscard]] static auto is_relative(const char* const path) noexcept -> bool {
	return path[0] != '/' && path[0] != '\\' && (path[0] == '\0' || path[1] != ':');
}

/* A script would be handed to cmd.exe, which reads its arguments by rules of its own: quoting for
   it cannot be made safe. */
[[nodiscard]] static auto is_script(const wide_text& path) noexcept -> bool {

	const wchar_t* const end = path._data + path._size - 1U;
	return path._size > 4U && (::CompareStringOrdinal(end - 4, 4, L".bat", 4, TRUE) == CSTR_EQUAL || ::CompareStringOrdinal(end - 4, 4, L".cmd", 4, TRUE) == CSTR_EQUAL);
}

/* The full name of file: in directory when it is relative with one, in PATH when it has none and
   searches. The current directory is not searched, unlike what Windows does. */
[[nodiscard]] static auto find_program(wide_text& path, const char* const file, const bool searches, const char* const directory) noexcept -> ca::error {

	if (!searches || has_directory(file)) {
		if (directory != nullptr && is_relative(file)) {
			add(path, directory);
			push(path, L'\\');
		}
		add(path, file);
		if (finish_path(path))
			return NONE;
		return path._failed != NONE ? path._failed : ca::errc::no_entry;
	}
	const auto value = ca::sys::getenv("PATH");
	if (!value || *file == '\0')
		return ca::errc::no_entry;
	wide_text list{nullptr, 0U, 0U, NONE};
	add(list, value->data());
	push(list, L';');
	bool found = false;
	path._size = 0U;
	for (ca::usz i = 0U; i < list._size && list._failed == NONE && path._failed == NONE && !found; ++i) {
		if (list._data[i] != L';') {
			if (list._data[i] != L'"')
				push(path, list._data[i]);
			continue;
		}
		if (path._size != 0U) {
			push(path, L'\\');
			add(path, file);
			found = finish_path(path);
		}
		if (!found)
			path._size = 0U;
	}
	const ca::error error = list._failed != NONE ? list._failed : path._failed;
	free_text(list);
	return error != NONE || found ? error : ca::errc::no_entry;
}


// -- STREAMS ----------------------------------------------------------------

/* An inheritable copy of what fd is; null when fd is a standard stream this process has not. */
[[nodiscard]] static auto copy_stream(const int fd, HANDLE& copy) noexcept -> ca::error {

	copy = nullptr;
	if (fd == -1)
		return NONE;
	HANDLE source = nullptr;
	if (ca::sys::impl::is_native(fd)) {
		source = ca::sys::impl::pipe_handle(fd);
		if (source == nullptr) [[unlikely]]
			return ca::errc::bad_descriptor;
	}
	else {
		const auto handle = ca::sys::impl::handle_of(fd);
		if (!handle) [[unlikely]]
			return fd < 3 ? NONE : handle.error();
		source = *handle;
	}
	if (::DuplicateHandle(::GetCurrentProcess(), source, ::GetCurrentProcess(), &copy, 0U, TRUE, DUPLICATE_SAME_ACCESS) == 0) [[unlikely]] {
		copy = nullptr;
		return ca::sys::impl::windows_error();
	}
	return NONE;
}


// -- STARTING ---------------------------------------------------------------

/* CreateProcessW, handing down streams and no other handle. */
[[nodiscard]] static auto create(const wchar_t* const program, wchar_t* const line, wchar_t* const block, const wchar_t* const directory, HANDLE (&streams)[3], const bool leads_group, PROCESS_INFORMATION& made) noexcept -> ca::error {

	HANDLE inherited[3];
	ca::usz count = 0U;
	for (const HANDLE stream : streams) {
		if (stream != nullptr)
			inherited[count++] = stream;
	}
	SIZE_T size = 0U;
	::InitializeProcThreadAttributeList(nullptr, 1U, 0U, &size);
	const auto memory = ca::sys::mallocarray(1U, size);
	if (!memory) [[unlikely]]
		return memory.error();
	STARTUPINFOEXW startup{};
	        startup.StartupInfo.cb = sizeof(startup);
	   startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	 startup.StartupInfo.hStdInput = streams[0];
	startup.StartupInfo.hStdOutput = streams[1];
	 startup.StartupInfo.hStdError = streams[2];
	       startup.lpAttributeList = static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(*memory);
	ca::error error = NONE;
	if (::InitializeProcThreadAttributeList(startup.lpAttributeList, 1U, 0U, &size) == 0) [[unlikely]]
		error = ca::sys::impl::windows_error();
	else {
		const DWORD flags = EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT | (leads_group ? CREATE_NEW_PROCESS_GROUP : 0U);
		const bool listed = count == 0U || ::UpdateProcThreadAttribute(startup.lpAttributeList, 0U, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, count * sizeof(HANDLE), nullptr, nullptr) != 0;
		if (!listed || ::CreateProcessW(program, line, nullptr, nullptr, count != 0U ? TRUE : FALSE, flags, block, directory, &startup.StartupInfo, &made) == 0) [[unlikely]]
			error = ::GetLastError() == ERROR_BAD_EXE_FORMAT ? ca::error{ENOEXEC} : ca::sys::impl::windows_error();
		::DeleteProcThreadAttributeList(startup.lpAttributeList);
	}
	ca::sys::free(*memory);
	return error;
}

[[nodiscard]] static auto find_directory(wide_text& directory, const char* const path) noexcept -> ca::error {

	add(directory, path);
	push(directory, L'\0');
	if (directory._failed != NONE) [[unlikely]]
		return directory._failed;
	const DWORD attributes = ::GetFileAttributesW(directory._data);
	if (attributes == INVALID_FILE_ATTRIBUTES)
		return ca::sys::impl::windows_error();
	return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0U ? NONE : ca::errc::not_a_directory;
}

[[nodiscard]] static auto start(const char* const file, const bool searches, char* const* const argv, char* const* const envp, const changes& asked, const ca::sys::spawn_options& options) noexcept -> ca::result<ca::i32> {

	const auto group = options.process_group();
	if (group && *group != 0) [[unlikely]]
		return failed(ca::errc::not_supported);
	wide_text program{nullptr, 0U, 0U, NONE};
	wide_text line{nullptr, 0U, 0U, NONE};
	wide_text block{nullptr, 0U, 0U, NONE};
	wide_text directory{nullptr, 0U, 0U, NONE};
	HANDLE streams[3]{};
	PROCESS_INFORMATION made{};
	ca::error error = asked._directory != nullptr ? find_directory(directory, asked._directory) : NONE;
	if (error == NONE)
		error = find_program(program, file, searches, asked._directory);
	if (error == NONE && is_script(program))
		error = ca::errc::not_supported;
	if (error == NONE)
		error = build_line(line, argv);
	if (error == NONE && envp != nullptr)
		error = build_block(block, envp);
	for (int stream = 0; stream < 3 && error == NONE; ++stream)
		error = copy_stream(asked._streams[stream], streams[stream]);
	if (error == NONE)
		error = create(program._data, line._data, block._data, directory._data, streams, group.has_value(), made);
	for (const HANDLE stream : streams) {
		if (stream != nullptr)
			::CloseHandle(stream);
	}
	free_text(program);
	free_text(line);
	free_text(block);
	free_text(directory);
	if (error != NONE) [[unlikely]]
		return failed(error);
	::CloseHandle(made.hThread);
	const auto kept = ca::sys::impl::add_child(static_cast<ca::i32>(made.dwProcessId), made.hProcess);
	if (!kept) [[unlikely]] {
		::TerminateProcess(made.hProcess, 1U);
		::CloseHandle(made.hProcess);
		return kept.propagate();
	}
	return static_cast<ca::i32>(made.dwProcessId);
}

[[nodiscard]] auto ca::sys::impl::start_child(const char* const file, const bool searches, char* const* const argv, char* const* const envp, const ca::sys::spawn_actions* const actions, const ca::sys::spawn_options& options) noexcept -> ca::result<ca::i32> {

	constexpr changes none{nullptr, {0, 1, 2}};
	const changes* const asked = actions != nullptr ? ca::sys::impl::spawn_actions_layout::changes_of(*actions) : &none;
	return start(file, searches, argv, envp, asked != nullptr ? *asked : none, options);
}

#endif
