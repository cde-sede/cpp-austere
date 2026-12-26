#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/impl/native_object.hpp"
#include "3-system/io/epoll_events.hpp"
#include "3-system/memory/free.hpp"
#include "3-system/memory/mallocarray.hpp"
#include "3-system/process/getpid.hpp"
#include "3-system/process/impl/child_table.hpp"
#include "3-system/process/kill.hpp"
#include "3-system/process/pidfd_open.hpp"
#include "3-system/process/pidfd_send_signal.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/try_waitpid.hpp"
#include "3-system/process/waitpid.hpp"
#include "3-system/sync/mutex.hpp"

/* The Windows version of the calls on processes, over process handles. */
#if ca_platform(windows)

#include "3-system/error/impl/windows_error.hpp"

#include <windows.h>

namespace ca {


	namespace sys {


		namespace impl {

			struct child_entry final {
					using self = ca::sys::impl::child_entry;
					self* _next;
					HANDLE _process;
					ca::i32 _id;
			}; // struct child_entry

			/* @DOC What sys::pidfd_open gives: readable once _process has ended. */
			struct process_object final {
					using self = ca::sys::impl::process_object;
					ca::sys::impl::native_object _object;
					HANDLE _process;
					ca::i32 _id;
			}; // struct process_object

		} // namespace impl

	} // namespace sys

} // namespace ca

   using child_entry = ca::sys::impl::child_entry; // ns-leak: ignore
using process_object = ca::sys::impl::process_object; // ns-leak: ignore

/* The exit code of a process sys::kill ended, its low byte the signal. */
static constexpr DWORD KILLED = 0xE0CA0000U;

/* How often waitpid looks at more children than Windows waits for at once, in milliseconds. */
static constexpr DWORD GLANCE = 10U;

static constinit ca::mutex children_lock; // file-state: ignore
static constinit child_entry* children = nullptr; // file-state: ignore

[[nodiscard]] static auto failed(const ca::error error) noexcept -> ca::failure<ca::error> {

	ca::sys::set_last_error(error);
	return ca::failure{error};
}

[[nodiscard]] static auto has_ended(const HANDLE process) noexcept -> bool {
	return ::WaitForSingleObject(process, 0U) == WAIT_OBJECT_0;
}

/* Exit code or exception, as the signal a process elsewhere dies by. */
[[nodiscard]] static auto status_from(const ca::i32 id, const DWORD code) noexcept -> ca::sys::wait_status {

	if ((code & 0xFFFFFF00U) == KILLED)
		return ca::sys::wait_status{id, false, static_cast<int>(code & 0xFFU)};
	switch (code) {
		case STATUS_ACCESS_VIOLATION:
		case STATUS_STACK_OVERFLOW:
			return ca::sys::wait_status{id, false, ca::sys::signals::segv};
		case STATUS_CONTROL_C_EXIT:
			return ca::sys::wait_status{id, false, ca::sys::signals::interrupt};
		case STATUS_ILLEGAL_INSTRUCTION:
			return ca::sys::wait_status{id, false, 4};
		case STATUS_BREAKPOINT:
			return ca::sys::wait_status{id, false, 5};
		case STATUS_INTEGER_DIVIDE_BY_ZERO:
			return ca::sys::wait_status{id, false, 8};
		default:
			break;
	}
	if ((code & 0xF0000000U) == 0xC0000000U)
		return ca::sys::wait_status{id, false, ca::sys::signals::abort};
	return ca::sys::wait_status{id, true, static_cast<int>(code)};
}


// -- CHILDREN ---------------------------------------------------------------

[[nodiscard]] auto ca::sys::impl::add_child(const ca::i32 id, void* const process) noexcept -> ca::result<void> {

	const auto block = ca::sys::mallocarray(1U, sizeof(child_entry));
	if (!block) [[unlikely]]
		return block.propagate();
	child_entry* const entry = static_cast<child_entry*>(*block);
	children_lock.lock();
	*entry = child_entry{children, process, id};
	children = entry;
	children_lock.unlock();
	return ca::result<void>{};
}

/* Whether id is a child not reaped; children_lock held. */
[[nodiscard]] static auto is_child(const ca::i32 id) noexcept -> bool {

	for (const child_entry* entry = children; entry != nullptr; entry = entry->_next) {
		if (entry->_id == id)
			return true;
	}
	return false;
}

/* Reaps child pid, or any for -1, if it has ended. */
[[nodiscard]] auto ca::sys::try_waitpid(const ca::i32 pid) noexcept -> ca::result<ca::optional<ca::sys::wait_status>> {

	if (pid == 0 || pid < -1) [[unlikely]]
		return failed(ca::errc::not_supported);
	bool exists = false;
	child_entry* ended = nullptr;
	children_lock.lock();
	for (child_entry** link = &children; *link != nullptr; link = &(*link)->_next) {
		if (pid != -1 && (*link)->_id != pid)
			continue;
		exists = true;
		if (has_ended((*link)->_process)) {
			ended = *link;
			*link = ended->_next;
			break;
		}
	}
	children_lock.unlock();
	if (!exists)
		return failed(ca::errc::no_child);
	if (ended == nullptr)
		return ca::optional<ca::sys::wait_status>{};
	DWORD code = 0U;
	::GetExitCodeProcess(ended->_process, &code);
	const ca::sys::wait_status status = status_from(ended->_id, code);
	::CloseHandle(ended->_process);
	ca::sys::free(ended);
	return ca::optional<ca::sys::wait_status>{status};
}

/* Waits until a child pid stands for ends, or a moment; on copies, as another thread may reap. */
static auto await_children(const ca::i32 pid) noexcept -> void {

	HANDLE copies[MAXIMUM_WAIT_OBJECTS];
	DWORD count = 0U;
	bool all = true;
	children_lock.lock();
	for (const child_entry* entry = children; entry != nullptr; entry = entry->_next) {
		if (pid != -1 && entry->_id != pid)
			continue;
		if (count < MAXIMUM_WAIT_OBJECTS && ::DuplicateHandle(::GetCurrentProcess(), entry->_process, ::GetCurrentProcess(), &copies[count], SYNCHRONIZE, FALSE, 0U) != 0)
			++count;
		else
			all = false;
	}
	children_lock.unlock();
	if (count != 0U)
		::WaitForMultipleObjects(count, copies, FALSE, all ? INFINITE : GLANCE);
	else if (!all)
		::Sleep(GLANCE);
	for (DWORD i = 0U; i < count; ++i)
		::CloseHandle(copies[i]);
}

[[nodiscard]] auto ca::sys::waitpid(const ca::i32 pid) noexcept -> ca::result<ca::sys::wait_status> {
	for (;;) {
		const auto ended = ca::sys::try_waitpid(pid);
		if (!ended) [[unlikely]]
			return ended.propagate();
		const auto& status = *ended;
		if (status)
			return *status;
		await_children(pid);
	}
}


// -- SIGNALS ----------------------------------------------------------------

/* Windows has no signals: those that end a program end it, at once and for certain. */
[[nodiscard]] static auto send(const HANDLE process, const int signal) noexcept -> ca::result<void> {

	switch (signal) {
		case 0:
			return ca::result<void>{};
		case ca::sys::signals::hangup:
		case ca::sys::signals::interrupt:
		case ca::sys::signals::quit:
		case ca::sys::signals::abort:
		case ca::sys::signals::kill:
		case ca::sys::signals::terminate:
			break;
		default:
			return failed(ca::errc::not_supported);
	}
	if (::TerminateProcess(process, KILLED | static_cast<DWORD>(signal)) != 0 || has_ended(process))
		return ca::result<void>{};
	return ca::failure{ca::sys::impl::windows_error()};
}

/* A handle to process id, the caller's to close. */
[[nodiscard]] static auto open_process(const ca::i32 id, const DWORD access) noexcept -> ca::result<HANDLE> {

	const HANDLE process = ::OpenProcess(access, FALSE, static_cast<DWORD>(id));
	if (process != nullptr) [[likely]]
		return process;
	if (::GetLastError() == ERROR_INVALID_PARAMETER)
		return failed(ca::errc::no_process);
	return ca::failure{ca::sys::impl::windows_error()};
}

[[nodiscard]] auto ca::sys::kill(const ca::i32 pid, const int signal) noexcept -> ca::result<void> {

	if (pid <= 0) [[unlikely]]
		return failed(ca::errc::not_supported);
	const auto process = open_process(pid, PROCESS_TERMINATE | SYNCHRONIZE);
	if (!process) [[unlikely]]
		return process.propagate();
	children_lock.lock();
	const bool exists = is_child(pid) || !has_ended(*process);
	children_lock.unlock();
	auto sent = exists ? send(*process, signal) : ca::result<void>{failed(ca::errc::no_process)};
	::CloseHandle(*process);
	return sent;
}


// -- PROCESS DESCRIPTORS ----------------------------------------------------

[[nodiscard]] static auto object_from(ca::sys::impl::native_object& object) noexcept -> process_object& {
	return reinterpret_cast<process_object&>(object);
}

[[nodiscard]] static auto ready_process(ca::sys::impl::native_object& object, const ca::u32 wanted) noexcept -> ca::u32 {
	return has_ended(object_from(object)._process) ? wanted & ca::sys::epoll_events::readable : 0U;
}

[[nodiscard]] static auto waitable_process(ca::sys::impl::native_object& object, const ca::u32 wanted) noexcept -> void* {
	return (wanted & ca::sys::epoll_events::readable) != 0U ? object_from(object)._process : nullptr;
}

[[nodiscard]] static auto close_process(ca::sys::impl::native_object& object) noexcept -> ca::result<void> {

	::CloseHandle(object_from(object)._process);
	ca::sys::free(&object);
	return ca::result<void>{};
}

static constexpr ca::sys::impl::object_operations_table operations{nullptr, nullptr, &ready_process, &waitable_process, &close_process};

[[nodiscard]] auto ca::sys::pidfd_open(const ca::i32 pid) noexcept -> ca::result<int> {

	if (pid <= 0) [[unlikely]]
		return failed(ca::errc::invalid_argument);
	const auto process = open_process(pid, PROCESS_TERMINATE | SYNCHRONIZE);
	if (!process) [[unlikely]]
		return process.propagate();
	const auto block = ca::sys::mallocarray(1U, sizeof(process_object));
	if (!block) [[unlikely]] {
		::CloseHandle(*process);
		return block.propagate();
	}
	process_object& made = *ca::construct_at(static_cast<process_object*>(*block));
	made._object._operations = &operations;
	made._object._nonblocking.store<ca::memory_order::relaxed>(false);
	made._process = *process;
	     made._id = pid;
	const auto fd = ca::sys::impl::adopt_object(made._object);
	if (!fd) [[unlikely]]
		static_cast<void>(close_process(made._object));
	return fd;
}

[[nodiscard]] auto ca::sys::pidfd_send_signal(const int pidfd, const int signal) noexcept -> ca::result<void> {

	ca::sys::impl::native_object* const object = ca::sys::impl::object_of(pidfd);
	if (object == nullptr || object->_operations != &operations) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	const process_object& target = object_from(*object);
	children_lock.lock();
	const bool exists = is_child(target._id) || !has_ended(target._process);
	children_lock.unlock();
	return exists ? send(target._process, signal) : ca::result<void>{failed(ca::errc::no_process)};
}

[[nodiscard]] auto ca::sys::getpid(void) noexcept -> ca::i32 {
	return static_cast<ca::i32>(::GetCurrentProcessId());
}

#endif
