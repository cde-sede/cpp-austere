#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/mutex.hpp"
#include "3-system/thread/impl/ordered_keys.hpp"

#if ca_platform(windows)
#	include <windows.h>
#else
#	include <pthread.h>
#endif


static constexpr ca::usz KEYS = 32U;
static constexpr int PASSES = 4;

struct ordered_key final { // ns-leak: ignore
		using self = ordered_key;
		void (*_on_exit)(void*);
		ca::sys::exit_stage _stage;
}; // struct ordered_key

static ordered_key keys[KEYS]; // file-state: ignore
static constinit ca::atomic<ca::usz> created{0U}; // file-state: ignore
static constinit ca::mutex creating; // file-state: ignore
#if ca_platform(windows)
static DWORD dispatcher = FLS_OUT_OF_INDEXES; // file-state: ignore
static constinit ca::atomic<bool> unloading{false}; // file-state: ignore
#else
static pthread_key_t dispatcher{}; // file-state: ignore
#endif
static constinit thread_local void* values[KEYS]{};
static constinit thread_local bool armed = false;

static auto run_stage(const ca::sys::exit_stage stage, const ca::usz count) noexcept -> bool {

	bool ran = false;
	for (ca::usz key = count; key-- != 0U;) {
		void* const value = values[key];
		if (value == nullptr || keys[key]._stage != stage)
			continue;
		values[key] = nullptr;
		keys[key]._on_exit(value);
		ran = true;
	}
	return ran;
}

/* armed stays set: values the callbacks store are seen by the next pass, not by a new dispatch. */
static auto dispatch(void*) noexcept -> void {

	armed = true;
	const ca::usz count = created.load<ca::memory_order::acquire>();
	for (int pass = 0; pass < PASSES; ++pass) {
		bool ran = run_stage(ca::sys::exit_stage::user, count);
		ran = run_stage(ca::sys::exit_stage::buffers, count) || ran;
		ran = run_stage(ca::sys::exit_stage::memory, count) || ran;
		if (!ran)
			return;
	}
}

#if ca_platform(windows)

/* Fiber-local storage: its callback runs before any module's own thread-exit code, which may free
   the thread_local values. */
static auto WINAPI dispatch_unless_unloading(void* const value) noexcept -> void { // trailing-return: ignore
	if (!unloading.load<ca::memory_order::acquire>())
		dispatch(value);
}

/* At exit, and when the DLL ca is linked into unloads: FlsFree calls back for every thread, on this
   one, and a callback left registered would outlive its code. */
[[gnu::destructor]] static auto release_dispatcher(void) noexcept -> void {

	unloading.store<ca::memory_order::release>(true);
	if (dispatcher != FLS_OUT_OF_INDEXES)
		::FlsFree(dispatcher);
}

static auto create_dispatcher(void) noexcept -> int {

	dispatcher = ::FlsAlloc(&dispatch_unless_unloading);
	return dispatcher != FLS_OUT_OF_INDEXES ? 0 : ca::errc::try_again.code();
}

static auto arm_dispatcher(void) noexcept -> int {

	if (unloading.load<ca::memory_order::acquire>() || ::FlsSetValue(dispatcher, &armed) != 0)
		return 0;
	return ca::errc::out_of_memory.code();
}

#else

static auto create_dispatcher(void) noexcept -> int {
	return ::pthread_key_create(&dispatcher, &dispatch);
}

static auto arm_dispatcher(void) noexcept -> int {
	return ::pthread_setspecific(dispatcher, &armed);
}

#endif

[[nodiscard]] auto ca::sys::impl::create_ordered_key(void (* const on_exit)(void*), const ca::sys::exit_stage stage) noexcept -> ca::result<ca::usz> {

	creating.lock();
	const ca::usz count = created.load<ca::memory_order::relaxed>();
	int code = count == KEYS ? ca::errc::try_again.code() : 0;
	if (code == 0 && count == 0U)
		code = create_dispatcher();
	if (code == 0) {
		keys[count] = ordered_key{on_exit, stage};
		created.store<ca::memory_order::release>(count + 1U);
	}
	creating.unlock();
	if (code != 0) [[unlikely]]
		return ca::failure{ca::error{code}};
	return count;
}

[[nodiscard]] auto ca::sys::impl::set_ordered_key(const ca::usz key, void* const value) noexcept -> ca::result<void> {

	if (key >= created.load<ca::memory_order::acquire>()) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	values[key] = value;
	if (value == nullptr || armed)
		return ca::result<void>{};
	const int code = arm_dispatcher();
	if (code != 0) [[unlikely]]
		return ca::failure{ca::error{code}};
	armed = true;
	return ca::result<void>{};
}
