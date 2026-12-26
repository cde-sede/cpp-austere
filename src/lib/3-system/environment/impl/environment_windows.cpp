#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/compare_bytes.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/environment/environ.hpp"
#include "3-system/environment/getenv.hpp"
#include "3-system/environment/setenv.hpp"
#include "3-system/environment/unsetenv.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/memory/free.hpp"
#include "3-system/memory/mallocarray.hpp"
#include "3-system/sync/mutex.hpp"

/* The Windows version of the environment: the block of the process, which every library sees, read
   as UTF-8 through a copy made again when the block has changed. */
#if ca_platform(windows)

#include "3-system/error/impl/windows_error.hpp"

#include <windows.h>
#undef environ

namespace ca {


	namespace sys {


		namespace impl {

			/* @DOC One allocation: the list of entries, their text, and the block they were made of,
			   _size units long. */
			struct environment_copy final {
					using self = ca::sys::impl::environment_copy;
					char** _entries;
					const wchar_t* _block;
					ca::usz _size;
			}; // struct environment_copy

		} // namespace impl

	} // namespace sys

} // namespace ca

static constinit ca::mutex copy_lock; // file-state: ignore
static constinit ca::sys::impl::environment_copy current{nullptr, nullptr, 0U}; // file-state: ignore

[[nodiscard]] static auto failed(const ca::error error) noexcept -> ca::failure<ca::error> {

	ca::sys::set_last_error(error);
	return ca::failure{error};
}

/* Units in block, its last end included, and the entries it has. */
[[nodiscard]] static auto measure(const wchar_t* const block, ca::usz& entries) noexcept -> ca::usz {

	ca::usz size = 0U;
	entries = 0U;
	while (block[size] != L'\0') {
		while (block[size] != L'\0')
			++size;
		++size;
		++entries;
	}
	return size + 1U;
}

/* Makes current the copy of block; left as it is when there is no memory. */
static auto copy_block(const wchar_t* const block, const ca::usz size, const ca::usz entries) noexcept -> void {

	const int bytes = ::WideCharToMultiByte(CP_UTF8, 0U, block, static_cast<int>(size), nullptr, 0, nullptr, nullptr);
	const ca::usz list = (entries + 1U) * sizeof(char*);
	const auto memory = ca::sys::mallocarray(1U, list + size * sizeof(wchar_t) + static_cast<ca::usz>(bytes));
	if (!memory) [[unlikely]]
		return;
	char** const made = static_cast<char**>(*memory);
	wchar_t* const kept = reinterpret_cast<wchar_t*>(made + entries + 1U);
	char* at = reinterpret_cast<char*>(kept + size);
	ca::copy_bytes(kept, block, size * sizeof(wchar_t));
	::WideCharToMultiByte(CP_UTF8, 0U, block, static_cast<int>(size), at, bytes, nullptr, nullptr);
	for (ca::usz i = 0U; i < entries; ++i) {
		made[i] = at;
		while (*at != '\0')
			++at;
		++at;
	}
	made[entries] = nullptr;
	if (current._entries != nullptr)
		ca::sys::free(current._entries);
	current = ca::sys::impl::environment_copy{made, kept, size};
}

[[nodiscard]] auto ca::sys::environ(void) noexcept -> char* const* {

	wchar_t* const block = ::GetEnvironmentStringsW();
	if (block == nullptr) [[unlikely]]
		return nullptr;
	ca::usz entries = 0U;
	const ca::usz size = measure(block, entries);
	copy_lock.lock();
	if (current._size != size || ca::compare_bytes(reinterpret_cast<const char*>(current._block), reinterpret_cast<const char*>(block), size * sizeof(wchar_t)) != 0)
		copy_block(block, size, entries);
	char* const* const list = current._entries;
	copy_lock.unlock();
	::FreeEnvironmentStringsW(block);
	return list;
}

[[nodiscard]] static auto lowered(const char unit) noexcept -> char {
	return unit >= 'A' && unit <= 'Z' ? static_cast<char>(unit + ('a' - 'A')) : unit;
}

/* Names differ by more than the case of their letters. */
[[nodiscard]] auto ca::sys::getenv(const char* const name) noexcept -> ca::optional<ca::sv::str> {

	if (*name == '\0') [[unlikely]]
		return ca::nullopt;
	for (char* const* entry = ca::sys::environ(); entry != nullptr && *entry != nullptr; ++entry) {
		ca::usz i = 0U;
		while (name[i] != '\0' && lowered(name[i]) == lowered((*entry)[i]))
			++i;
		if (name[i] == '\0' && (*entry)[i] == '=')
			return ca::sv::str{*entry + i + 1U};
	}
	return ca::nullopt;
}

/* text as UTF-16, the caller's to free. */
[[nodiscard]] static auto widen(const char* const text) noexcept -> ca::result<wchar_t*> {

	const int units = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0);
	if (units == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	const auto memory = ca::sys::mallocarray(static_cast<ca::usz>(units), sizeof(wchar_t));
	if (!memory) [[unlikely]]
		return memory.propagate();
	wchar_t* const wide = static_cast<wchar_t*>(*memory);
	::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, units);
	return wide;
}

/* Sets name to value, null to remove it. */
[[nodiscard]] static auto change(const char* const name, const char* const value) noexcept -> ca::result<void> {

	bool valid = *name != '\0';
	for (const char* at = name; *at != '\0'; ++at)
		valid = valid && *at != '=';
	if (!valid) [[unlikely]]
		return failed(ca::errc::invalid_argument);
	const auto wide_name = widen(name);
	if (!wide_name) [[unlikely]]
		return wide_name.propagate();
	const auto wide_value = value != nullptr ? widen(value) : ca::result<wchar_t*>{nullptr};
	ca::result<void> done{};
	if (!wide_value) [[unlikely]]
		done = wide_value.propagate();
	else if (::SetEnvironmentVariableW(*wide_name, *wide_value) == 0 && ::GetLastError() != ERROR_ENVVAR_NOT_FOUND) [[unlikely]]
		done = ca::failure{ca::sys::impl::windows_error()};
	if (wide_value && *wide_value != nullptr)
		ca::sys::free(*wide_value);
	ca::sys::free(*wide_name);
	return done;
}

[[nodiscard]] auto ca::sys::setenv(const char* const name, const char* const value, const bool overwrite) noexcept -> ca::result<void> {

	if (!overwrite && ca::sys::getenv(name))
		return ca::result<void>{};
	return change(name, value);
}

[[nodiscard]] auto ca::sys::unsetenv(const char* const name) noexcept -> ca::result<void> {
	return change(name, nullptr);
}

#endif
