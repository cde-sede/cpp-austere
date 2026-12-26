#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/io/epoll_events.hpp"
#include "3-system/io/impl/afd.hpp"

#if ca_platform(windows)

#include <stddef.h>
#include <windows.h>
#include <winternl.h>

static_assert(sizeof(ca::sys::impl::afd_status) == sizeof(IO_STATUS_BLOCK));
static_assert(offsetof(ca::sys::impl::afd_status, _information) == offsetof(IO_STATUS_BLOCK, Information));

 using create_function = NTSTATUS(NTAPI*)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG); // ns-leak: ignore
using control_function = NTSTATUS(NTAPI*)(HANDLE, HANDLE, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK, ULONG, PVOID, ULONG, PVOID, ULONG); // ns-leak: ignore
 using cancel_function = NTSTATUS(NTAPI*)(HANDLE, PIO_STATUS_BLOCK, PIO_STATUS_BLOCK); // ns-leak: ignore

static constexpr ULONG POLL = 0x00012024U;

static constexpr ca::u32 RECEIVE = 0x1U;
static constexpr ca::u32 SEND = 0x4U;
static constexpr ca::u32 DISCONNECT = 0x8U;
static constexpr ca::u32 ABORT = 0x10U;
static constexpr ca::u32 ACCEPT = 0x80U;
static constexpr ca::u32 CONNECT_FAIL = 0x100U;

static constinit ca::atomic<create_function> create_variant{nullptr}; // file-state: ignore
static constinit ca::atomic<control_function> control_variant{nullptr}; // file-state: ignore
static constinit ca::atomic<cancel_function> cancel_variant{nullptr}; // file-state: ignore

/* A function of ntdll, in every process: found by name, once, as nothing else would need its import
   library. */
template <typename F>
[[nodiscard]] static auto native(ca::atomic<F>& variant, const char* const name) noexcept -> F {

	F function = variant.template load<ca::memory_order::relaxed>();
	if (function == nullptr) [[unlikely]] {
		function = reinterpret_cast<F>(reinterpret_cast<void*>(::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), name)));
		variant.template store<ca::memory_order::relaxed>(function);
	}
	return function;
}

[[nodiscard]] auto ca::sys::impl::to_afd(const ca::u32 wanted) noexcept -> ca::u32 {

	ca::u32 events = ABORT | CONNECT_FAIL | ca::sys::impl::afd_local_close;
	if ((wanted & ca::sys::epoll_events::readable) != 0U)
		events |= RECEIVE | ACCEPT | DISCONNECT;
	if ((wanted & ca::sys::epoll_events::peer_closed) != 0U)
		events |= DISCONNECT;
	if ((wanted & ca::sys::epoll_events::writable) != 0U)
		events |= SEND;
	return events;
}

[[nodiscard]] auto ca::sys::impl::from_afd(const ca::u32 events) noexcept -> ca::u32 {

	ca::u32 ready = 0U;
	if ((events & (RECEIVE | ACCEPT)) != 0U)
		ready |= ca::sys::epoll_events::readable;
	if ((events & DISCONNECT) != 0U)
		ready |= ca::sys::epoll_events::readable | ca::sys::epoll_events::peer_closed;
	if ((events & SEND) != 0U)
		ready |= ca::sys::epoll_events::writable;
	if ((events & (ABORT | CONNECT_FAIL)) != 0U)
		ready |= ca::sys::epoll_events::readable | ca::sys::epoll_events::writable | ca::sys::epoll_events::peer_closed | ca::sys::epoll_events::error | ca::sys::epoll_events::hangup;
	return ready;
}

[[nodiscard]] auto ca::sys::impl::afd_open(void) noexcept -> ca::result<void*> {

	const create_function create = native(create_variant, "NtCreateFile");
	wchar_t path[] = L"\\Device\\Afd\\ca";
	UNICODE_STRING name{sizeof(path) - sizeof(wchar_t), sizeof(path), path};
	OBJECT_ATTRIBUTES attributes{};
	    attributes.Length = sizeof(attributes);
	attributes.ObjectName = &name;
	IO_STATUS_BLOCK status{};
	HANDLE handle = nullptr;
	const NTSTATUS made = create(&handle, SYNCHRONIZE, &attributes, &status, nullptr, 0U, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN, 0U, nullptr, 0U);
	if (made < 0) [[unlikely]] {
		ca::sys::set_last_error(ca::errc::not_supported);
		return ca::failure{ca::errc::not_supported};
	}
	return handle;
}

[[nodiscard]] auto ca::sys::impl::afd_poll(void* const afd, void* const event, const bool posts, ca::sys::impl::afd_status& status, ca::sys::impl::afd_request& request, const ca::usz size) noexcept -> bool {

	const control_function control = native(control_variant, "NtDeviceIoControlFile");
	status._status = ca::sys::impl::afd_pending;
	return control(afd, event, nullptr, posts ? &status : nullptr, reinterpret_cast<IO_STATUS_BLOCK*>(&status), POLL, &request, static_cast<ULONG>(size), &request, static_cast<ULONG>(size)) >= 0;
}

auto ca::sys::impl::afd_cancel(void* const afd, ca::sys::impl::afd_status& status) noexcept -> void {

	const cancel_function cancel = native(cancel_variant, "NtCancelIoFileEx");
	IO_STATUS_BLOCK ignored{};
	static_cast<void>(cancel(afd, reinterpret_cast<IO_STATUS_BLOCK*>(&status), &ignored));
}

#endif
