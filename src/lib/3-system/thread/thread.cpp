#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/memory/free.hpp"
#include "3-system/memory/mallocarray.hpp"
#include "3-system/memory/mmap_anonymous.hpp"
#include "3-system/memory/mprotect.hpp"
#include "3-system/memory/munmap.hpp"
#include "3-system/memory/page_size.hpp"
#include "3-system/memory/protection.hpp"
#include "3-system/process/impl/clone_onto.hpp"
#include "3-system/syscall/syscalls.hpp"
#include "3-system/thread/futex_wait.hpp"
#include "3-system/thread/futex_wake.hpp"
#include "3-system/thread/impl/thread_exit.hpp"
#include "3-system/thread/impl/tls.hpp"
#include "3-system/thread/thread.hpp"

#if ca_platform(windows)
#	include "3-system/error/impl/windows_error.hpp"

#	include <windows.h>
#else
#	include <pthread.h>
#endif
#if ca_platform(linux)
#	include <sys/syscall.h>
#	include <unistd.h>
#endif
#if ca_platform(linux) && ca_architecture(x86_64)
#	include <linux/futex.h>
#	include <linux/sched.h>
#endif


namespace ca {


	namespace sys {


		namespace impl {

			/* @DOC What a thread and its owner share. On raw clone it is the top of the stack, and _id
			   is the kernel's: set before clone returns, cleared when the thread has left user
			   space for good. On pthreads and Windows it is a block of its own, freed by join, and
			   the thread sets _id (STARTING until then) and clears it once entry returned. */
			struct thread_control final {
					using self = ca::sys::impl::thread_control;
					static constexpr ca::u32 STARTING = ~ca::u32{0U};
					ca::atomic<ca::u32> _id;
					void (*_entry)(void*);
					void* _argument;
				#if ca_platform(windows)
					HANDLE _handle;
				#else
					pthread_t _handle;
				#endif
			}; // struct thread_control

		} // namespace impl

	} // namespace sys

} // namespace ca

static constexpr ca::usz MAXIMUM_STACK = ca::usz{1U} << 47U;

#if ca_platform(windows)

static auto WINAPI run_hosted(void* const argument) noexcept -> DWORD { // trailing-return: ignore

	ca::sys::impl::thread_control& control = *static_cast<ca::sys::impl::thread_control*>(argument);
	control._id.store<ca::memory_order::release>(::GetCurrentThreadId());
	ca::sys::futex_wake(control._id, ~ca::u32{0U});
	control._entry(control._argument);
	control._id.store<ca::memory_order::release>(0U);
	return 0U;
}

/* stack_size reserved, committed as it is touched; the system adds the guard page. */
[[nodiscard]] static auto create_hosted(ca::sys::impl::thread_control& control, const ca::usz stack_size) noexcept -> ca::result<void> {

	control._handle = ::CreateThread(nullptr, stack_size, &run_hosted, &control, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
	if (control._handle == nullptr) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
}

[[nodiscard]] static auto join_hosted(ca::sys::impl::thread_control* const control) noexcept -> ca::result<void> {

	if (::WaitForSingleObject(control->_handle, INFINITE) != WAIT_OBJECT_0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	::CloseHandle(control->_handle);
	ca::sys::free(control);
	return ca::result<void>{};
}

#else

/* What pthreads take out of the stack for themselves: guard page, descriptor, static TLS. */
static constexpr ca::usz PTHREAD_SHARE = ca::usz{64U} * 1024U;

[[nodiscard]] static auto pthread_error(const int code) noexcept -> ca::failure<ca::error> {
	return ca::failure{ca::error{code}};
}

[[nodiscard]] static auto own_id(void) noexcept -> ca::u32 {

#if ca_platform(linux) && ca_architecture(x86_64)
	return static_cast<ca::u32>(ca::syscall::gettid().value_or(1));
#elif ca_platform(linux)
	return static_cast<ca::u32>(::syscall(SYS_gettid));
#elif ca_platform(macos)
	__uint64_t id = 0U;
	static_cast<void>(::pthread_threadid_np(nullptr, &id));
	return static_cast<ca::u32>(id) & 0x7FFF'FFFFU;
#else
	return 1U;
#endif
}

static auto run_hosted(void* const argument) noexcept -> void* {

	ca::sys::impl::thread_control& control = *static_cast<ca::sys::impl::thread_control*>(argument);
	control._id.store<ca::memory_order::release>(own_id());
	ca::sys::futex_wake(control._id, ~ca::u32{0U});
	control._entry(control._argument);
	control._id.store<ca::memory_order::release>(0U);
	return nullptr;
}

[[nodiscard]] static auto create_hosted(ca::sys::impl::thread_control& control, const ca::usz stack_size) noexcept -> ca::result<void> {

	const ca::usz page = ca::sys::page_size();
	pthread_attr_t attributes;
	if (const int code = ::pthread_attr_init(&attributes); code != 0) [[unlikely]]
		return pthread_error(code);
	int code = ::pthread_attr_setstacksize(&attributes, (stack_size + PTHREAD_SHARE + page - 1U) & ~(page - 1U));
	if (code == 0) [[likely]]
		code = ::pthread_create(&control._handle, &attributes, &run_hosted, &control);
	static_cast<void>(::pthread_attr_destroy(&attributes));
	if (code != 0) [[unlikely]]
		return pthread_error(code);
	return ca::result<void>{};
}

[[nodiscard]] static auto join_hosted(ca::sys::impl::thread_control* const control) noexcept -> ca::result<void> {

	if (const int code = ::pthread_join(control->_handle, nullptr); code != 0) [[unlikely]]
		return pthread_error(code);
	ca::sys::free(control);
	return ca::result<void>{};
}

#endif

[[nodiscard]] static auto start_hosted(void (* const entry)(void*), void* const argument, const ca::usz stack_size) noexcept -> ca::result<ca::sys::impl::thread_control*> {

	auto block = ca::sys::mallocarray(1U, sizeof(ca::sys::impl::thread_control));
	if (!block) [[unlikely]]
		return block.propagate();
	ca::sys::impl::thread_control* const control = ca::construct_at(static_cast<ca::sys::impl::thread_control*>(*block));
	control->_id.store<ca::memory_order::relaxed>(ca::sys::impl::thread_control::STARTING);
	   control->_entry = entry;
	control->_argument = argument;
	const auto created = create_hosted(*control, stack_size);
	if (!created) [[unlikely]] {
		ca::sys::free(control);
		return created.propagate();
	}
	return control;
}

#if ca_platform(linux) && ca_architecture(x86_64)

static constexpr ca::isz THREAD_FLAGS = CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD | CLONE_SYSVSEM | CLONE_SETTLS | CLONE_PARENT_SETTID | CLONE_CHILD_CLEARTID;
static constexpr ca::usz TLS_OFFSET = 64U;

static_assert(sizeof(ca::sys::impl::thread_control) <= TLS_OFFSET);

static auto run(void* const argument) noexcept -> int {

	const ca::sys::impl::thread_control& control = *static_cast<ca::sys::impl::thread_control*>(argument);
	control._entry(control._argument);
	ca::sys::impl::finish_thread();
	return 0;
}

static auto stack_canary(void) noexcept -> ca::u64 {

	ca::u64 canary = 0U;
	asm("movq %%fs:0x28, %0" : "=r"(canary));
	return canary;
}

#endif

[[nodiscard]] auto ca::sys::thread::make(void (* const entry)(void*), void* const argument, const ca::usz stack_size) noexcept -> ca::result<self> {

	if (stack_size < MINIMUM_STACK_SIZE || stack_size > MAXIMUM_STACK) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
#if ca_platform(linux) && ca_architecture(x86_64)
	const ca::sys::impl::tls_image image = ca::sys::impl::program_tls;
	if (image._align != 0U) {
		const ca::usz page = ca::sys::page_size();
		const ca::usz stack = (stack_size + page - 1U) & ~(page - 1U);
		const ca::usz top = (TLS_OFFSET + ca::sys::impl::tls_area_size(image) + page - 1U) & ~(page - 1U);
		auto mapping = ca::sys::mmap_anonymous(page + stack + top, ca::sys::protection::read | ca::sys::protection::write);
		if (!mapping) [[unlikely]]
			return mapping.propagate();
		auto guarded = ca::sys::mprotect(ca::span<ca::byte>{mapping->data(), page}, ca::sys::protection::none);
		if (!guarded) [[unlikely]] {
			static_cast<void>(ca::sys::munmap(*mapping));
			return guarded.propagate();
		}
		ca::byte* const stack_top = mapping->data() + page + stack;
		ca::sys::impl::thread_control* const control = ca::construct_at(reinterpret_cast<ca::sys::impl::thread_control*>(stack_top));
		   control->_entry = entry;
		control->_argument = argument;
		const ca::u64 pointer = ca::sys::impl::install_tls(image, reinterpret_cast<char*>(stack_top) + TLS_OFFSET, stack_canary());
		ca::i32* const word = reinterpret_cast<ca::i32*>(&control->_id);
		const auto child = ca::sys::impl::clone_onto(THREAD_FLAGS, stack_top, word, word, pointer, &run, control);
		if (!child) [[unlikely]] {
			static_cast<void>(ca::sys::munmap(*mapping));
			return child.propagate();
		}
		return self{*mapping, control};
	}
#endif
	const auto control = start_hosted(entry, argument, stack_size);
	if (!control) [[unlikely]]
		return control.propagate();
	return self{ca::span<ca::byte>{}, *control};
}

auto ca::sys::thread::id(void) const noexcept -> ca::i32 {

	ca::u32 id = _control->_id.load<ca::memory_order::acquire>();
	while (id == ca::sys::impl::thread_control::STARTING) {
		ca::sys::futex_wait(_control->_id, id);
		id = _control->_id.load<ca::memory_order::acquire>();
	}
	return static_cast<ca::i32>(id);
}

/* Raw clone waits without futex_wait: the kernel's wake for CLONE_CHILD_CLEARTID is a shared one,
   which a private waiter never sees. */
[[nodiscard]] auto ca::sys::thread::join(void) noexcept -> ca::result<void> {

	if (_control == nullptr) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	ca::sys::impl::thread_control* const control = ca::exchange(_control, nullptr);
#if ca_platform(linux) && ca_architecture(x86_64)
	if (_mapping.data() != nullptr) {
		for (;;) {
			const ca::u32 id = control->_id.load<ca::memory_order::acquire>();
			if (id == 0U)
				break;
			static_cast<void>(ca::syscall::futex(reinterpret_cast<ca::u32*>(&control->_id), FUTEX_WAIT, id, nullptr, nullptr, 0));
		}
		return ca::sys::munmap(_mapping);
	}
#endif
	return join_hosted(control);
}

[[nodiscard]] auto ca::sys::thread::cleanup(void) noexcept -> ca::result<void> {

	if (_control == nullptr)
		return ca::result<void>{};
	return this->join();
}
