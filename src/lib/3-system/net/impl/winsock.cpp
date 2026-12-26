#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/epoll_events.hpp"
#include "3-system/net/accept.hpp"
#include "3-system/net/bind.hpp"
#include "3-system/net/connect.hpp"
#include "3-system/net/impl/open_socket.hpp"
#include "3-system/net/impl/sockaddr_ipv4.hpp"
#include "3-system/net/impl/sockaddr_unix.hpp"
#include "3-system/net/impl/socket_constants.hpp"
#include "3-system/net/impl/winsock.hpp"
#include "3-system/net/listen.hpp"
#include "3-system/net/local_endpoint.hpp"
#include "3-system/net/peer_endpoint.hpp"
#include "3-system/net/receive_from.hpp"
#include "3-system/net/send.hpp"
#include "3-system/net/send_to.hpp"
#include "3-system/net/set_socket_option.hpp"
#include "3-system/net/shutdown.hpp"
#include "3-system/net/socket_error.hpp"
#include "3-system/sync/mutex.hpp"

/* The Windows version of the socket calls that are system calls elsewhere; what is made of them
   (tcp_listen, tcp_connect, ...) is shared. */
#if ca_platform(windows)

#include <winsock2.h>
#include <mstcpip.h>
#include <stddef.h>
#include <windows.h>

static_assert(sizeof(ca::sys::impl::sockaddr_ipv4) == sizeof(::sockaddr_in));
static_assert(offsetof(ca::sys::impl::sockaddr_ipv4, _family) == offsetof(::sockaddr_in, sin_family));
static_assert(offsetof(ca::sys::impl::sockaddr_ipv4, _port) == offsetof(::sockaddr_in, sin_port));
static_assert(offsetof(ca::sys::impl::sockaddr_ipv4, _address) == offsetof(::sockaddr_in, sin_addr));
static_assert(ca::sys::impl::address_family_ipv4 == AF_INET);
static_assert(ca::sys::impl::socket_stream == SOCK_STREAM && ca::sys::impl::socket_datagram == SOCK_DGRAM);
static_assert(ca::sys::impl::protocol_tcp == IPPROTO_TCP && ca::sys::impl::protocol_udp == IPPROTO_UDP);
static_assert(ca::sys::impl::tcp_no_delay == TCP_NODELAY);
static_assert(ca::sys::impl::shut_read == SD_RECEIVE && ca::sys::impl::shut_write == SD_SEND && ca::sys::impl::shut_both == SD_BOTH);
static_assert(ca::sys::impl::socket_level == SOL_SOCKET);
static_assert(ca::sys::impl::socket_error == SO_ERROR && ca::sys::impl::socket_keep_alive == SO_KEEPALIVE);

/* SIO_BASE_HANDLE and SIO_UDP_CONNRESET, which not every header has. */
static constexpr DWORD BASE_HANDLE = 0x48000022U;
static constexpr DWORD UDP_CONNRESET = 0x9800000CU;

/* Handles above this (times 4) are refused; a process has nowhere near a million. */
static constexpr ca::u32 SOCKETS = 1U << 20U;

/* Winsock tells nobody whether a socket is nonblocking: one bit each. */
static constinit ca::atomic<ca::u32> nonblocking[SOCKETS / 32U]{}; // file-state: ignore
static constinit ca::atomic<bool> started{false}; // file-state: ignore
static constinit ca::mutex starting; // file-state: ignore

[[nodiscard]] static auto translated(const int code) noexcept -> ca::error {
	switch (code) {
		case WSAEWOULDBLOCK:
			return ca::errc::try_again;
		case WSAEINTR:
			return ca::errc::interrupted;
		case WSAEBADF:
		case WSAENOTSOCK:
			return ca::errc::bad_descriptor;
		case WSAEACCES:
			return ca::errc::access_denied;
		case WSAEFAULT:
			return ca::errc::bad_address;
		case WSAEINVAL:
		case WSAEDESTADDRREQ:
			return ca::errc::invalid_argument;
		case WSAEMFILE:
			return ca::errc::too_many_files;
		case WSAEINPROGRESS:
			return ca::errc::in_progress;
		case WSAEALREADY:
			return ca::errc::already_in_progress;
		case WSAENOPROTOOPT:
		case WSAEPROTONOSUPPORT:
		case WSAESOCKTNOSUPPORT:
		case WSAEOPNOTSUPP:
			return ca::errc::not_supported;
		case WSAEAFNOSUPPORT:
		case WSAEPFNOSUPPORT:
			return ca::errc::address_family_not_supported;
		case WSAEADDRINUSE:
			return ca::errc::address_in_use;
		case WSAEADDRNOTAVAIL:
			return ca::errc::address_not_available;
		case WSAECONNABORTED:
			return ca::errc::connection_aborted;
		case WSAECONNRESET:
		case WSAENETRESET:
			return ca::errc::connection_reset;
		case WSAENOBUFS:
			return ca::errc::out_of_memory;
		case WSAEISCONN:
			return ca::errc::already_connected;
		case WSAENOTCONN:
			return ca::errc::not_connected;
		case WSAESHUTDOWN:
			return ca::errc::broken_pipe;
		case WSAETIMEDOUT:
			return ca::errc::timed_out;
		case WSAECONNREFUSED:
			return ca::errc::connection_refused;
		default:
			return ca::errc::io_error;
	}
}

[[nodiscard]] static auto recorded(const ca::error error) noexcept -> ca::failure<ca::error> {

	ca::sys::set_last_error(error);
	return ca::failure{error};
}

[[nodiscard]] static auto winsock_error(void) noexcept -> ca::failure<ca::error> {
	return recorded(translated(::WSAGetLastError()));
}

/* The SOCKET of fd; INVALID_SOCKET, which every call refuses, for any other descriptor. */
[[nodiscard]] static auto socket_or_none(const int fd) noexcept -> SOCKET {
	return ca::sys::impl::is_socket(fd) ? static_cast<SOCKET>(ca::sys::impl::socket_of(fd)) : INVALID_SOCKET;
}

[[nodiscard]] static auto bounded(const ca::usz size) noexcept -> int {
	return size < 0x7ffff000U ? static_cast<int>(size) : 0x7ffff000;
}

[[nodiscard]] static auto start(void) noexcept -> ca::result<void> {

	if (started.load<ca::memory_order::acquire>())
		return ca::result<void>{};
	starting.lock();
	WSADATA about;
	const int code = started.load<ca::memory_order::relaxed>() ? 0 : ::WSAStartup(MAKEWORD(2, 2), &about);
	if (code == 0)
		started.store<ca::memory_order::release>(true);
	starting.unlock();
	if (code != 0) [[unlikely]]
		return recorded(translated(code));
	return ca::result<void>{};
}


// -- DESCRIPTORS ------------------------------------------------------------

[[nodiscard]] static auto receive(const int fd, const ca::span<ca::byte> buffer) noexcept -> ca::result<ca::usz> {

	const int got = ::recv(socket_or_none(fd), reinterpret_cast<char*>(buffer.data()), bounded(buffer.size()), 0);
	if (got != SOCKET_ERROR) [[likely]]
		return static_cast<ca::usz>(got);
	const int code = ::WSAGetLastError();
	if (code == WSAESHUTDOWN)
		return ca::usz{0U};
	if (code == WSAEWOULDBLOCK)
		ca::sys::impl::report_change(fd, ca::sys::epoll_events::readable);
	return recorded(translated(code));
}

[[nodiscard]] static auto close_socket(const int fd) noexcept -> ca::result<void> {

	const ca::u32 index = static_cast<ca::u32>(fd & ca::sys::impl::NATIVE_MASK);
	nonblocking[index / 32U].fetch_and(~(1U << (index % 32U)));
	if (::closesocket(static_cast<SOCKET>(ca::sys::impl::socket_of(fd))) == SOCKET_ERROR) [[unlikely]]
		return winsock_error();
	return ca::result<void>{};
}

[[nodiscard]] static auto is_nonblocking(const int fd) noexcept -> ca::result<bool> {

	const ca::u32 index = static_cast<ca::u32>(fd & ca::sys::impl::NATIVE_MASK);
	return (nonblocking[index / 32U].load<ca::memory_order::relaxed>() & (1U << (index % 32U))) != 0U;
}

[[nodiscard]] static auto set_nonblocking(const int fd, const bool on) noexcept -> ca::result<void> {

	u_long mode = on ? 1U : 0U;
	if (::ioctlsocket(static_cast<SOCKET>(ca::sys::impl::socket_of(fd)), static_cast<long>(FIONBIO), &mode) == SOCKET_ERROR) [[unlikely]]
		return winsock_error();
	const ca::u32 index = static_cast<ca::u32>(fd & ca::sys::impl::NATIVE_MASK);
	if (on)
		nonblocking[index / 32U].fetch_or(1U << (index % 32U));
	else
		nonblocking[index / 32U].fetch_and(~(1U << (index % 32U)));
	return ca::result<void>{};
}

[[nodiscard]] static auto base_of(const int fd) noexcept -> ca::result<ca::u64> {

	SOCKET base = INVALID_SOCKET;
	DWORD size = 0U;
	if (::WSAIoctl(static_cast<SOCKET>(ca::sys::impl::socket_of(fd)), BASE_HANDLE, nullptr, 0U, &base, sizeof(base), &size, nullptr, nullptr) == SOCKET_ERROR) [[unlikely]]
		return winsock_error();
	return static_cast<ca::u64>(base);
}

static constexpr ca::sys::impl::descriptor_operations operations{&receive, &ca::sys::send, &close_socket, &is_nonblocking, &set_nonblocking, &base_of};

/* A descriptor for made, set as flags ask; made is closed on failure. */
[[nodiscard]] static auto adopt(const SOCKET made, const int flags) noexcept -> ca::result<int> {

	const ca::u64 index = static_cast<ca::u64>(made) >> 2U;
	if (index >= SOCKETS || (made & 3U) != 0U) [[unlikely]] {
		::closesocket(made);
		return recorded(ca::errc::too_many_files);
	}
	const int fd = ca::sys::impl::NATIVE | static_cast<int>(index);
	const auto set = set_nonblocking(fd, (flags & ca::fs::impl::NONBLOCK) != 0);
	if (!set) [[unlikely]] {
		::closesocket(made);
		return set.propagate();
	}
	return fd;
}

[[nodiscard]] auto ca::sys::impl::open_socket(const int family, const int type, const int protocol, const int flags) noexcept -> ca::result<int> {

	if ((flags & ~(ca::fs::impl::CLOEXEC | ca::fs::impl::NONBLOCK)) != 0) [[unlikely]]
		return recorded(ca::errc::invalid_argument);
	const auto ready = start();
	if (!ready) [[unlikely]]
		return ready.propagate();
	const SOCKET made = ::WSASocketW(family, type, protocol, nullptr, 0U, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
	if (made == INVALID_SOCKET) [[unlikely]]
		return winsock_error();
	if (type == SOCK_DGRAM) {
		BOOL reports = FALSE;
		DWORD size = 0U;
		static_cast<void>(::WSAIoctl(made, UDP_CONNRESET, &reports, sizeof(reports), nullptr, 0U, &size, nullptr, nullptr));
	}
	ca::sys::impl::socket_operations.store<ca::memory_order::release>(&operations);
	return adopt(made, flags);
}

auto ca::sys::impl::discard_socket(const int fd) noexcept -> void {
	static_cast<void>(close_socket(fd));
}


// -- CONNECTIONS ------------------------------------------------------------

[[nodiscard]] auto ca::sys::bind(const int fd, const ca::sys::ipv4_endpoint endpoint) noexcept -> ca::result<void> {

	const ca::sys::impl::sockaddr_ipv4 address = ca::sys::impl::to_sockaddr(endpoint);
	if (::bind(socket_or_none(fd), reinterpret_cast<const ::sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR) [[unlikely]]
		return winsock_error();
	return ca::result<void>{};
}

[[nodiscard]] auto ca::sys::listen(const int fd, const int backlog) noexcept -> ca::result<void> {

	if (::listen(socket_or_none(fd), backlog < 0 ? SOMAXCONN : backlog) == SOCKET_ERROR) [[unlikely]]
		return winsock_error();
	return ca::result<void>{};
}

[[nodiscard]] auto ca::sys::accept(const int fd, const int flags) noexcept -> ca::result<int> {

	if ((flags & ~(ca::fs::impl::CLOEXEC | ca::fs::impl::NONBLOCK)) != 0) [[unlikely]]
		return recorded(ca::errc::invalid_argument);
	const SOCKET peer = ::accept(socket_or_none(fd), nullptr, nullptr);
	if (peer == INVALID_SOCKET) {
		const int code = ::WSAGetLastError();
		if (code == WSAEWOULDBLOCK)
			ca::sys::impl::report_change(fd, ca::sys::epoll_events::readable);
		return recorded(code == WSAECONNRESET ? ca::errc::connection_aborted : translated(code));
	}
	::SetHandleInformation(reinterpret_cast<HANDLE>(peer), HANDLE_FLAG_INHERIT, 0U);
	return adopt(peer, flags);
}

[[nodiscard]] auto ca::sys::connect(const int fd, const ca::sys::ipv4_endpoint endpoint) noexcept -> ca::result<void> {

	const ca::sys::impl::sockaddr_ipv4 address = ca::sys::impl::to_sockaddr(endpoint);
	if (::connect(socket_or_none(fd), reinterpret_cast<const ::sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR) {
		const int code = ::WSAGetLastError();
		return recorded(code == WSAEWOULDBLOCK ? ca::errc::in_progress : translated(code));
	}
	return ca::result<void>{};
}

/* A socket not bound yet has no name to Winsock; elsewhere it is 0.0.0.0 port 0. */
[[nodiscard]] auto ca::sys::local_endpoint(const int fd) noexcept -> ca::result<ca::sys::ipv4_endpoint> {

	ca::sys::impl::sockaddr_ipv4 address{};
	int length = sizeof(address);
	if (::getsockname(socket_or_none(fd), reinterpret_cast<::sockaddr*>(&address), &length) == SOCKET_ERROR) {
		if (::WSAGetLastError() == WSAEINVAL)
			return ca::sys::ipv4_endpoint{};
		return winsock_error();
	}
	return ca::sys::impl::checked_endpoint(address, static_cast<ca::usz>(length));
}

[[nodiscard]] auto ca::sys::peer_endpoint(const int fd) noexcept -> ca::result<ca::sys::ipv4_endpoint> {

	ca::sys::impl::sockaddr_ipv4 address{};
	int length = sizeof(address);
	if (::getpeername(socket_or_none(fd), reinterpret_cast<::sockaddr*>(&address), &length) == SOCKET_ERROR) [[unlikely]]
		return winsock_error();
	return ca::sys::impl::checked_endpoint(address, static_cast<ca::usz>(length));
}

[[nodiscard]] auto ca::sys::socket_error(const int fd) noexcept -> ca::result<void> {

	int pending = 0;
	int length = sizeof(pending);
	if (::getsockopt(socket_or_none(fd), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&pending), &length) == SOCKET_ERROR) [[unlikely]]
		return winsock_error();
	if (pending != 0) [[unlikely]]
		return ca::failure{translated(pending)};
	return ca::result<void>{};
}

/* SO_REUSEADDR here would let another socket take a port in use; what it does elsewhere, binding
   over connections that linger, is what Windows does without any option. */
[[nodiscard]] auto ca::sys::set_socket_option(const int fd, const ca::sys::socket_option option, const bool on) noexcept -> ca::result<void> {

	const SOCKET socket = socket_or_none(fd);
	const BOOL value = on ? TRUE : FALSE;
	int level = SOL_SOCKET;
	int name = SO_KEEPALIVE;
	switch (option) {
		case ca::sys::socket_option::reuse_address:
			return socket == INVALID_SOCKET ? ca::result<void>{recorded(ca::errc::bad_descriptor)} : ca::result<void>{};
		case ca::sys::socket_option::reuse_port:
			return recorded(ca::errc::not_supported);
		case ca::sys::socket_option::keep_alive:
			break;
		case ca::sys::socket_option::no_delay:
			level = IPPROTO_TCP;
			 name = TCP_NODELAY;
			break;
	}
	if (::setsockopt(socket, level, name, reinterpret_cast<const char*>(&value), sizeof(value)) == SOCKET_ERROR) [[unlikely]]
		return winsock_error();
	return ca::result<void>{};
}

[[nodiscard]] auto ca::sys::shutdown(const int fd, const ca::sys::shutdown_side side) noexcept -> ca::result<void> {

	const int how = side == ca::sys::shutdown_side::read ? SD_RECEIVE : side == ca::sys::shutdown_side::write ? SD_SEND : SD_BOTH;
	if (::shutdown(socket_or_none(fd), how) == SOCKET_ERROR) [[unlikely]]
		return winsock_error();
	return ca::result<void>{};
}


// -- TRANSFERS --------------------------------------------------------------

[[nodiscard]] auto ca::sys::send(const int fd, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	const int sent = ::send(socket_or_none(fd), reinterpret_cast<const char*>(bytes.data()), bounded(bytes.size()), 0);
	if (sent != SOCKET_ERROR) [[likely]]
		return static_cast<ca::usz>(sent);
	const int code = ::WSAGetLastError();
	if (code == WSAEWOULDBLOCK)
		ca::sys::impl::report_change(fd, ca::sys::epoll_events::writable);
	return recorded(code == WSAECONNABORTED ? ca::errc::broken_pipe : translated(code));
}

[[nodiscard]] auto ca::sys::send_to(const int fd, const ca::span<const ca::byte> bytes, const ca::sys::ipv4_endpoint endpoint) noexcept -> ca::result<ca::usz> {

	const ca::sys::impl::sockaddr_ipv4 address = ca::sys::impl::to_sockaddr(endpoint);
	const int sent = ::sendto(socket_or_none(fd), reinterpret_cast<const char*>(bytes.data()), bounded(bytes.size()), 0, reinterpret_cast<const ::sockaddr*>(&address), sizeof(address));
	if (sent == SOCKET_ERROR) [[unlikely]] {
		if (::WSAGetLastError() == WSAEWOULDBLOCK)
			ca::sys::impl::report_change(fd, ca::sys::epoll_events::writable);
		return winsock_error();
	}
	return static_cast<ca::usz>(sent);
}

[[nodiscard]] auto ca::sys::receive_from(const int fd, const ca::span<ca::byte> buffer) noexcept -> ca::result<ca::sys::datagram> {

	ca::sys::impl::sockaddr_ipv4 address{};
	int length = sizeof(address);
	const int got = ::recvfrom(socket_or_none(fd), reinterpret_cast<char*>(buffer.data()), bounded(buffer.size()), 0, reinterpret_cast<::sockaddr*>(&address), &length);
	const int code = got == SOCKET_ERROR ? ::WSAGetLastError() : 0;
	const bool truncated = code == WSAEMSGSIZE;
	if (code != 0 && !truncated) {
		if (code == WSAEWOULDBLOCK)
			ca::sys::impl::report_change(fd, ca::sys::epoll_events::readable);
		return recorded(translated(code));
	}
	const auto from = ca::sys::impl::checked_endpoint(address, static_cast<ca::usz>(length));
	if (!from) [[unlikely]]
		return from.propagate();
	return ca::sys::datagram{truncated ? buffer.size() : static_cast<ca::usz>(got), truncated, *from};
}

#endif
