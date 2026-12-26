#include "1-primitives/config/platform.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/error_message.hpp"

#if ca_platform(windows)
#	include <stdlib.h>
#elif ca_platform(macos)
#	include <stdio.h>
#endif
#include <string.h>


#if ca_platform(linux)

/* glibc's texts (strerrordesc_np, glibc 2.39), indexed by Linux errno; null where Linux has no
   code. tests/sys_error_message.cpp compares them with the libc of the machine. */
static constexpr const char* MESSAGES[] = {
	"Success",
	"Operation not permitted",
	"No such file or directory",
	"No such process",
	"Interrupted system call",
	"Input/output error",
	"No such device or address",
	"Argument list too long",
	"Exec format error",
	"Bad file descriptor",
	"No child processes",
	"Resource temporarily unavailable",
	"Cannot allocate memory",
	"Permission denied",
	"Bad address",
	"Block device required",
	"Device or resource busy",
	"File exists",
	"Invalid cross-device link",
	"No such device",
	"Not a directory",
	"Is a directory",
	"Invalid argument",
	"Too many open files in system",
	"Too many open files",
	"Inappropriate ioctl for device",
	"Text file busy",
	"File too large",
	"No space left on device",
	"Illegal seek",
	"Read-only file system",
	"Too many links",
	"Broken pipe",
	"Numerical argument out of domain",
	"Numerical result out of range",
	"Resource deadlock avoided",
	"File name too long",
	"No locks available",
	"Function not implemented",
	"Directory not empty",
	"Too many levels of symbolic links",
	nullptr,
	"No message of desired type",
	"Identifier removed",
	"Channel number out of range",
	"Level 2 not synchronized",
	"Level 3 halted",
	"Level 3 reset",
	"Link number out of range",
	"Protocol driver not attached",
	"No CSI structure available",
	"Level 2 halted",
	"Invalid exchange",
	"Invalid request descriptor",
	"Exchange full",
	"No anode",
	"Invalid request code",
	"Invalid slot",
	nullptr,
	"Bad font file format",
	"Device not a stream",
	"No data available",
	"Timer expired",
	"Out of streams resources",
	"Machine is not on the network",
	"Package not installed",
	"Object is remote",
	"Link has been severed",
	"Advertise error",
	"Srmount error",
	"Communication error on send",
	"Protocol error",
	"Multihop attempted",
	"RFS specific error",
	"Bad message",
	"Value too large for defined data type",
	"Name not unique on network",
	"File descriptor in bad state",
	"Remote address changed",
	"Can not access a needed shared library",
	"Accessing a corrupted shared library",
	".lib section in a.out corrupted",
	"Attempting to link in too many shared libraries",
	"Cannot exec a shared library directly",
	"Invalid or incomplete multibyte or wide character",
	"Interrupted system call should be restarted",
	"Streams pipe error",
	"Too many users",
	"Socket operation on non-socket",
	"Destination address required",
	"Message too long",
	"Protocol wrong type for socket",
	"Protocol not available",
	"Protocol not supported",
	"Socket type not supported",
	"Operation not supported",
	"Protocol family not supported",
	"Address family not supported by protocol",
	"Address already in use",
	"Cannot assign requested address",
	"Network is down",
	"Network is unreachable",
	"Network dropped connection on reset",
	"Software caused connection abort",
	"Connection reset by peer",
	"No buffer space available",
	"Transport endpoint is already connected",
	"Transport endpoint is not connected",
	"Cannot send after transport endpoint shutdown",
	"Too many references: cannot splice",
	"Connection timed out",
	"Connection refused",
	"Host is down",
	"No route to host",
	"Operation already in progress",
	"Operation now in progress",
	"Stale file handle",
	"Structure needs cleaning",
	"Not a XENIX named type file",
	"No XENIX semaphores available",
	"Is a named type file",
	"Remote I/O error",
	"Disk quota exceeded",
	"No medium found",
	"Wrong medium type",
	"Operation canceled",
	"Required key not available",
	"Key has expired",
	"Key has been revoked",
	"Key was rejected by service",
	"Owner died",
	"State not recoverable",
	"Operation not possible due to RF-kill",
	"Memory page has hardware error",
};

#elif ca_platform(windows)

/* The codes past the C runtime's own table, with the texts Linux has. */
static auto message_of(const int code) noexcept -> const char* {
	switch (code) {
		case ca::errc::symlink_loop.code():                 return "Too many levels of symbolic links";
		case ca::errc::not_supported.code():                return "Operation not supported";
		case ca::errc::address_family_not_supported.code(): return "Address family not supported by protocol";
		case ca::errc::connection_refused.code():           return "Connection refused";
		case ca::errc::address_in_use.code():               return "Address already in use";
		case ca::errc::address_not_available.code():        return "Cannot assign requested address";
		case ca::errc::connection_aborted.code():           return "Software caused connection abort";
		case ca::errc::connection_reset.code():             return "Connection reset by peer";
		case ca::errc::already_connected.code():            return "Transport endpoint is already connected";
		case ca::errc::not_connected.code():                return "Transport endpoint is not connected";
		case ca::errc::already_in_progress.code():          return "Operation already in progress";
		case ca::errc::in_progress.code():                  return "Operation now in progress";
		case ca::errc::canceled.code():                     return "Operation canceled";
		case ca::errc::timed_out.code():                    return "Connection timed out";
		case ca::errc::not_recoverable.code():              return "State not recoverable";
		case ca::errc::protocol_error.code():               return "Protocol error";
		default:                                            return code >= 0 && code < _sys_nerr ? _sys_errlist[code] : nullptr;
	}
}

#endif

[[nodiscard]] auto ca::sys::error_message(const ca::error error) noexcept -> ca::sv::str {

#if ca_platform(linux)
	const int code = error.code();
	const char* const text = code >= 0 && code < static_cast<int>(sizeof(MESSAGES) / sizeof(*MESSAGES)) ? MESSAGES[code] : nullptr;
#elif ca_platform(windows)
	const char* const text = message_of(error.code());
#else
	const char* const text = error.code() > 0 && error.code() < ::sys_nerr ? ::sys_errlist[error.code()] : nullptr;
#endif
	if (text == nullptr)
		return ca::sv::str{"Unknown error"};
	return ca::sv::str{text};
}
