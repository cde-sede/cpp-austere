#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/impl/native_descriptor.hpp"
#include "3-system/file/impl/native_object.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/epoll_events.hpp"
#include "3-system/io/impl/pipe_end.hpp"
#include "3-system/io/pipe.hpp"
#include "3-system/memory/free.hpp"
#include "3-system/memory/mallocarray.hpp"
#include "3-system/sync/mutex.hpp"

#if ca_platform(windows)

#include "3-system/error/impl/windows_error.hpp"

#include <windows.h>
#include <winternl.h>

static constexpr DWORD CAPACITY = 65536U;

namespace ca {


	namespace sys {


		namespace impl {

			/* @DOC An overlapped operation; _done is set once it is over, and it is in flight while
			   _pending. */
			struct pipe_operation final {
					using self = ca::sys::impl::pipe_operation;
					OVERLAPPED _overlapped;
					HANDLE _done;
					bool _pending;
			}; // struct pipe_operation

			/* @DOC One end. _probe is a read of no bytes, over when there is something to read or the
			   other end is closed, on an end that writes too; _transfer the reads and writes.
			   _copy holds what the write in flight writes. _peer is the other end when it is of
			   this process, -1 when not. */
			struct pipe_end final {
					using self = ca::sys::impl::pipe_end;
					ca::sys::impl::native_object _object;
					ca::sys::impl::pipe_operation _probe;
					ca::sys::impl::pipe_operation _transfer;
					HANDLE _pipe;
					HANDLE _wait;
					ca::byte* _copy;
					ca::mutex _lock;
					int _fd;
					int _peer;
					bool _reads;
			}; // struct pipe_end

			/* @DOC FILE_PIPE_LOCAL_INFORMATION. */
			struct pipe_status final {
					using self = ca::sys::impl::pipe_status;
					ULONG _type;
					ULONG _configuration;
					ULONG _maximum_instances;
					ULONG _current_instances;
					ULONG _inbound_quota;
					ULONG _available;
					ULONG _outbound_quota;
					ULONG _write_quota;
					ULONG _state;
					ULONG _end;
			}; // struct pipe_status

		} // namespace impl

	} // namespace sys

} // namespace ca

           using end = ca::sys::impl::pipe_end; // ns-leak: ignore
     using operation = ca::sys::impl::pipe_operation; // ns-leak: ignore
using query_function = NTSTATUS(NTAPI*)(HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, ULONG); // ns-leak: ignore

static constexpr ULONG LOCAL_INFORMATION = 24U;
static constexpr ULONG CONNECTED = 3U;

static constinit ca::atomic<query_function> query_variant{nullptr}; // file-state: ignore
static constinit ca::atomic<ca::u32> pipes{0U}; // file-state: ignore

[[nodiscard]] static auto end_of(ca::sys::impl::native_object& object) noexcept -> end& {
	return reinterpret_cast<end&>(object);
}

[[nodiscard]] static auto failed(const ca::error error) noexcept -> ca::failure<ca::error> {

	ca::sys::set_last_error(error);
	return ca::failure{error};
}

[[nodiscard]] static auto is_gone(const DWORD code) noexcept -> bool {
	return code == ERROR_BROKEN_PIPE || code == ERROR_NO_DATA || code == ERROR_PIPE_NOT_CONNECTED || code == ERROR_HANDLE_EOF;
}


// -- OPERATIONS -------------------------------------------------------------

static auto begin(operation& o) noexcept -> void {

	       o._overlapped = OVERLAPPED{};
	o._overlapped.hEvent = o._done;
	::ResetEvent(o._done);
}

/* Whether o is not in flight, after noting its end when it is over. */
[[nodiscard]] static auto is_settled(const end& e, operation& o) noexcept -> bool {

	DWORD done = 0U;
	if (o._pending && (::GetOverlappedResult(e._pipe, &o._overlapped, &done, FALSE) != 0 || ::GetLastError() != ERROR_IO_INCOMPLETE))
		o._pending = false;
	return !o._pending;
}

/* Ends o, whatever it was doing. */
static auto cancel(const end& e, operation& o) noexcept -> void {

	if (is_settled(e, o))
		return;
	DWORD done = 0U;
	::CancelIoEx(e._pipe, &o._overlapped);
	::GetOverlappedResult(e._pipe, &o._overlapped, &done, TRUE);
	o._pending = false;
}

/* A transfer from or to at, to its end: the bytes it moved, or the error of Windows. */
[[nodiscard]] static auto transfer(end& e, void* const at, const ca::usz size, DWORD& moved) noexcept -> DWORD {

	const DWORD wanted = size < 0x7ffff000U ? static_cast<DWORD>(size) : 0x7ffff000U;
	begin(e._transfer);
	const BOOL started = e._reads ? ::ReadFile(e._pipe, at, wanted, nullptr, &e._transfer._overlapped) : ::WriteFile(e._pipe, at, wanted, nullptr, &e._transfer._overlapped);
	if ((started != 0 || ::GetLastError() == ERROR_IO_PENDING) && ::GetOverlappedResult(e._pipe, &e._transfer._overlapped, &moved, TRUE) != 0) [[likely]]
		return 0U;
	return ::GetLastError();
}

/* Starts the probe unless it is in flight. */
static auto probe(end& e) noexcept -> void {

	if (!is_settled(e, e._probe))
		return;
	begin(e._probe);
	if (::ReadFile(e._pipe, &e, 0U, nullptr, &e._probe._overlapped) == 0 && ::GetLastError() == ERROR_IO_PENDING)
		e._probe._pending = true;
	else
		::SetEvent(e._probe._done);
}

[[nodiscard]] static auto status_of(const end& e) noexcept -> ca::sys::impl::pipe_status {

	query_function query = query_variant.load<ca::memory_order::relaxed>();
	if (query == nullptr) [[unlikely]] {
		query = reinterpret_cast<query_function>(reinterpret_cast<void*>(::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationFile")));
		query_variant.store<ca::memory_order::relaxed>(query);
	}
	ca::sys::impl::pipe_status status{};
	IO_STATUS_BLOCK ignored{};
	if (query(e._pipe, &ignored, &status, sizeof(status), LOCAL_INFORMATION) < 0) [[unlikely]]
		return ca::sys::impl::pipe_status{};
	return status;
}


// -- READING AND WRITING ----------------------------------------------------

[[nodiscard]] static auto read_pipe(ca::sys::impl::native_object& object, const ca::span<ca::byte> buffer) noexcept -> ca::result<ca::usz> {

	end& e = end_of(object);
	if (!e._reads) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	if (buffer.size() == 0U)
		return ca::usz{0U};
	for (;;) {
		e._lock.lock();
		const ca::sys::impl::pipe_status status = status_of(e);
		if (status._available != 0U && is_settled(e, e._probe)) {
			DWORD got = 0U;
			const DWORD code = transfer(e, buffer.data(), buffer.size(), got);
			e._lock.unlock();
			if (code == 0U || is_gone(code)) [[likely]]
				return static_cast<ca::usz>(got);
			::SetLastError(code);
			return ca::failure{ca::sys::impl::windows_error()};
		}
		const bool ended = status._available == 0U && status._state != CONNECTED;
		const bool refuses = status._available == 0U && object._nonblocking.load<ca::memory_order::relaxed>();
		if (!ended && !refuses)
			probe(e);
		e._lock.unlock();
		if (ended)
			return ca::usz{0U};
		if (refuses) {
			ca::sys::impl::report_change(e._fd, ca::sys::epoll_events::readable);
			return failed(ca::errc::try_again);
		}
		::WaitForSingleObject(e._probe._done, INFINITE);
	}
}

/* Straight from bytes, waiting for all of it. */
[[nodiscard]] static auto write_waiting(end& e, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	if (!is_settled(e, e._transfer)) {
		::WaitForSingleObject(e._transfer._done, INFINITE);
		static_cast<void>(is_settled(e, e._transfer));
	}
	DWORD done = 0U;
	const DWORD code = transfer(e, const_cast<ca::byte*>(bytes.data()), bytes.size(), done);
	if (code == 0U) [[likely]]
		return static_cast<ca::usz>(done);
	if (is_gone(code))
		return failed(ca::errc::broken_pipe);
	::SetLastError(code);
	return ca::failure{ca::sys::impl::windows_error()};
}

[[nodiscard]] static auto write_copied(end& e, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	const bool settled = is_settled(e, e._transfer);
	if (status_of(e)._state != CONNECTED)
		return failed(ca::errc::broken_pipe);
	if (!settled)
		return failed(ca::errc::try_again);
	if (e._copy == nullptr) {
		const auto block = ca::sys::mallocarray(1U, CAPACITY);
		if (!block) [[unlikely]]
			return block.propagate();
		e._copy = static_cast<ca::byte*>(*block);
	}
	const DWORD size = bytes.size() < CAPACITY ? static_cast<DWORD>(bytes.size()) : CAPACITY;
	ca::copy_bytes(e._copy, bytes.data(), size);
	begin(e._transfer);
	if (::WriteFile(e._pipe, e._copy, size, nullptr, &e._transfer._overlapped) != 0)
		return static_cast<ca::usz>(size);
	if (::GetLastError() == ERROR_IO_PENDING) {
		e._transfer._pending = true;
		return static_cast<ca::usz>(size);
	}
	if (is_gone(::GetLastError()))
		return failed(ca::errc::broken_pipe);
	return ca::failure{ca::sys::impl::windows_error()};
}

[[nodiscard]] static auto write_pipe(ca::sys::impl::native_object& object, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	end& e = end_of(object);
	if (e._reads) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	if (bytes.size() == 0U)
		return ca::usz{0U};
	e._lock.lock();
	const auto written = object._nonblocking.load<ca::memory_order::relaxed>() ? write_copied(e, bytes) : write_waiting(e, bytes);
	e._lock.unlock();
	if (written)
		ca::sys::impl::report_change(e._peer, ca::sys::epoll_events::readable);
	else if (written.error() == ca::errc::try_again)
		ca::sys::impl::report_change(e._fd, ca::sys::epoll_events::writable);
	return written;
}


// -- READINESS --------------------------------------------------------------

[[nodiscard]] static auto ready_pipe(ca::sys::impl::native_object& object, const ca::u32 wanted) noexcept -> ca::u32 {

	end& e = end_of(object);
	e._lock.lock();
	const ca::sys::impl::pipe_status status = status_of(e);
	const bool open = status._state == CONNECTED;
	const bool idle = e._reads || is_settled(e, e._transfer);
	e._lock.unlock();
	const ca::u32 ready = e._reads
		? (status._available != 0U ? ca::sys::epoll_events::readable : 0U) | (open ? 0U : ca::sys::epoll_events::hangup)
		: (idle || !open ? ca::sys::epoll_events::writable : 0U) | (open ? 0U : ca::sys::epoll_events::error);
	return ready & (wanted | ca::sys::epoll_events::error | ca::sys::epoll_events::hangup);
}

/* The end of the write in flight tells of the reader's too. Nothing announces that a writer is gone
   while bytes nobody asks for are left. */
[[nodiscard]] static auto waitable_pipe(ca::sys::impl::native_object& object, const ca::u32 wanted) noexcept -> void* {

	end& e = end_of(object);
	e._lock.lock();
	const bool writing = !e._reads && !is_settled(e, e._transfer);
	const bool ignored = e._reads && (wanted & ca::sys::epoll_events::readable) == 0U && status_of(e)._available != 0U;
	if (!writing && !ignored)
		probe(e);
	e._lock.unlock();
	if (ignored)
		return ca::sys::impl::unannounced();
	return writing ? e._transfer._done : e._probe._done;
}


// -- LIFECYCLE --------------------------------------------------------------

static auto destroy(end& e) noexcept -> void {

	::CloseHandle(e._pipe);
	if (e._probe._done != nullptr)
		::CloseHandle(e._probe._done);
	if (e._transfer._done != nullptr)
		::CloseHandle(e._transfer._done);
	if (e._copy != nullptr)
		ca::sys::free(e._copy);
	ca::sys::free(&e);
}

/* What a closed end was still writing is out, or its reader gone. */
static auto CALLBACK finish_writing(void* const argument, BOOLEAN) noexcept -> void { // trailing-return: ignore

	end& e = *static_cast<end*>(argument);
	e._lock.lock();
	const HANDLE wait = e._wait;
	e._lock.unlock();
	static_cast<void>(::UnregisterWait(wait));
	destroy(e);
}

/* Bytes sys::write took are written even so, as a pipe elsewhere holds them. */
[[nodiscard]] static auto close_pipe(ca::sys::impl::native_object& object) noexcept -> ca::result<void> {

	end& e = end_of(object);
	e._lock.lock();
	cancel(e, e._probe);
	const bool lingers = !is_settled(e, e._transfer) && ::RegisterWaitForSingleObject(&e._wait, e._transfer._done, &finish_writing, &e, INFINITE, WT_EXECUTEONLYONCE) != 0;
	if (!lingers)
		cancel(e, e._transfer);
	e._lock.unlock();
	if (!lingers)
		destroy(e);
	return ca::result<void>{};
}

static constexpr ca::sys::impl::object_operations_table operations{&read_pipe, &write_pipe, &ready_pipe, &waitable_pipe, &close_pipe};

/* Writes value as 16 digits. */
static auto append_digits(wchar_t*& at, const ca::u64 value) noexcept -> void {
	for (ca::u32 i = 0U; i < 16U; ++i)
		*at++ = L"0123456789abcdef"[(value >> (60U - 4U * i)) & 15U];
}

[[nodiscard]] auto ca::sys::impl::open_pipe(const bool overlapped_read, const bool overlapped_write) noexcept -> ca::result<ca::sys::impl::pipe_handles> {

	wchar_t name[] = L"\\\\.\\pipe\\ca-________________-________________";
	wchar_t* at = name + 12;
	LARGE_INTEGER ticks{};
	::QueryPerformanceCounter(&ticks);
	append_digits(at, (static_cast<ca::u64>(::GetCurrentProcessId()) << 32U) | pipes.fetch_add(1U));
	++at;
	append_digits(at, static_cast<ca::u64>(ticks.QuadPart));
	const HANDLE read = ::CreateNamedPipeW(name, PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE | (overlapped_read ? FILE_FLAG_OVERLAPPED : 0U),
		PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1U, CAPACITY, CAPACITY, 0U, nullptr);
	if (read == INVALID_HANDLE_VALUE) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	const HANDLE write = ::CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0U, nullptr, OPEN_EXISTING, overlapped_write ? FILE_FLAG_OVERLAPPED : 0U, nullptr);
	if (write == INVALID_HANDLE_VALUE) [[unlikely]] {
		const ca::error error = ca::sys::impl::windows_error();
		::CloseHandle(read);
		return ca::failure{error};
	}
	return ca::sys::impl::pipe_handles{read, write};
}

[[nodiscard]] auto ca::sys::impl::adopt_pipe_end(void* const handle, const bool reads, const bool nonblocking) noexcept -> ca::result<int> {

	const auto block = ca::sys::mallocarray(1U, sizeof(end));
	if (!block) [[unlikely]] {
		::CloseHandle(handle);
		return block.propagate();
	}
	end& e = *ca::construct_at(static_cast<end*>(*block));
	e._object._operations = &operations;
	e._object._nonblocking.store<ca::memory_order::relaxed>(nonblocking);
	             e._pipe = handle;
	             e._copy = nullptr;
	             e._peer = -1;
	            e._reads = reads;
	   e._probe._pending = false;
	e._transfer._pending = false;
	      e._probe._done = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
	   e._transfer._done = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (e._probe._done == nullptr || e._transfer._done == nullptr) [[unlikely]] {
		const ca::error error = ca::sys::impl::windows_error();
		destroy(e);
		return ca::failure{error};
	}
	const auto fd = ca::sys::impl::adopt_object(e._object);
	if (!fd) [[unlikely]] {
		destroy(e);
		return fd.propagate();
	}
	e._fd = *fd;
	return *fd;
}

[[nodiscard]] auto ca::sys::impl::pipe_handle(const int fd) noexcept -> void* {

	ca::sys::impl::native_object* const object = ca::sys::impl::object_of(fd);
	return object != nullptr && object->_operations == &operations ? end_of(*object)._pipe : nullptr;
}

[[nodiscard]] auto ca::sys::pipe(const int flags) noexcept -> ca::result<ca::sys::pipe_ends> {

	if ((flags & ~(ca::fs::impl::CLOEXEC | ca::fs::impl::NONBLOCK)) != 0) [[unlikely]]
		return failed(ca::errc::invalid_argument);
	const auto handles = ca::sys::impl::open_pipe(true, true);
	if (!handles) [[unlikely]]
		return handles.propagate();
	const bool nonblocking = (flags & ca::fs::impl::NONBLOCK) != 0;
	const auto read = ca::sys::impl::adopt_pipe_end(handles->_read, true, nonblocking);
	if (!read) [[unlikely]] {
		::CloseHandle(handles->_write);
		return read.propagate();
	}
	const auto write = ca::sys::impl::adopt_pipe_end(handles->_write, false, nonblocking);
	if (!write) [[unlikely]] {
		static_cast<void>(ca::sys::close(*read));
		return write.propagate();
	}
	end_of(*ca::sys::impl::object_of(*write))._peer = *read;
	return ca::sys::pipe_ends{*read, *write};
}

#endif
