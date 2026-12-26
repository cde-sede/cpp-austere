#include "1-primitives/config/platform.hpp"

#if ca_platform(windows)

#include "1-primitives/debug/trap.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/pe/impl/native.hpp"
#include "5-collections/string/str.hpp"
#include "5-collections/trace/context.hpp"
#include "6-resources/dl/impl/foreign.hpp"


/* The system says that something is missing or invalid, not which of the library and what it needs. */
[[nodiscard]] auto ca::dl::impl::foreign_open(const ca::sv::str name, const bool) noexcept -> ca::result<void*, ca::report<>> {

	auto text = ca::str::make(name);
	if (!text) [[unlikely]]
		return ca::context(text.error(), "loading {}", name);
	const auto opened = ca::pe::impl::open_module(text->c_str());
	static_cast<void>(text->cleanup());
	if (opened)
		return *opened;
	if (opened.error() == ca::errc::no_entry)
		return ca::context(opened.error(), "{}: not found, or a library it needs", name);
	if (opened.error() == ca::errc::invalid_argument)
		return ca::context(opened.error(), "{}: not a library for x86-64, or one it needs", name);
	return ca::context(opened.error(), "{}: cannot load", name);
}

[[nodiscard]] auto ca::dl::impl::foreign_find(void* const handle, const ca::sv::str name) noexcept -> ca::optional<void*> {

	auto text = ca::str::make(name);
	if (!text) [[unlikely]]
		return {};
	void* const address = ca::pe::impl::module_symbol(handle, text->c_str());
	static_cast<void>(text->cleanup());
	return address != nullptr ? ca::optional<void*>{address} : ca::optional<void*>{};
}

[[nodiscard]] auto ca::dl::impl::foreign_close(void* const handle) noexcept -> ca::result<void> {
	return ca::pe::impl::free_module(handle);
}

[[nodiscard]] auto ca::dl::impl::foreign_callable(void) noexcept -> bool {
	return true;
}

/* Calls are direct: nothing comes here. */
[[nodiscard]] auto ca::dl::impl::foreign_enter(void (*)(void)) noexcept -> ca::u64 {
	ca::trap();
}

auto ca::dl::impl::foreign_leave(ca::u64) noexcept -> void {
}

auto ca::dl::impl::foreign_hold(void) noexcept -> void {
}

auto ca::dl::impl::foreign_release(void) noexcept -> void {
}

auto ca::dl::impl::foreign_trampoline(void) noexcept -> void {
	ca::trap();
}

#endif
