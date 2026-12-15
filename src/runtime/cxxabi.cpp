/* What C++ code compiles to calls of, from libstdc++ or libc++abi, for programs linked without
   them or libc (see start_x86_64.cpp): guards of function-local statics, the pure and deleted
   virtual traps, and the global operator new and delete on malloc and free.

   A guard is the Itanium ABI's 64-bit word: the compiler tests its first byte; the first 32 bits
   are a futex word (DONE, PENDING, WAITING as libstdc++'s), the next 32 the thread running the
   initializer, so a recursive initialization traps instead of waiting on itself; the guard is
   reset first, so a context taking the trap leaves the static to initialize again. Without
   exceptions operator new cannot throw: it traps when memory runs out. Traps are ca::trap's,
   which a context may take. */

#include "1-primitives/atomic/atomic_ref.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/limits.hpp"
#include "3-system/syscall/syscalls.hpp"
#include "3-system/thread/futex_wait.hpp"
#include "3-system/thread/futex_wake.hpp"

#if ca_platform(linux) && ca_architecture(x86_64)

namespace std { // ns-leak: ignore

	enum class align_val_t : decltype(sizeof(0)) {}; // ns-leak: ignore

} // namespace std

extern "C" auto malloc(ca::usz size) noexcept -> void*; // ns-leak: ignore
extern "C" auto free(void* block) noexcept -> void; // ns-leak: ignore
extern "C" auto posix_memalign(void** out, ca::usz alignment, ca::usz size) noexcept -> int; // ns-leak: ignore

static constexpr ca::u32 DONE = 1U;
static constexpr ca::u32 PENDING = 0x100U;
static constexpr ca::u32 WAITING = 0x10000U;

static auto state_of(ca::i64* const guard) noexcept -> ca::atomic_ref<ca::u32> {
	return ca::atomic_ref<ca::u32>{reinterpret_cast<ca::u32*>(guard)[0]};
}

static auto owner_of(ca::i64* const guard) noexcept -> ca::atomic_ref<ca::u32> {
	return ca::atomic_ref<ca::u32>{reinterpret_cast<ca::u32*>(guard)[1]};
}

static auto thread_id(void) noexcept -> ca::u32 {

	const auto id = ca::syscall::gettid();
	return id ? static_cast<ca::u32>(*id) : 0U;
}

/* Sets state to done, or back to none when the initializer was abandoned, and wakes those
   waiting. */
static auto settle(ca::i64* const guard, const ca::u32 state) noexcept -> void {

	owner_of(guard).store<ca::memory_order::relaxed>(0U);
	const ca::u32 was = state_of(guard).exchange<ca::memory_order::release>(state);
	if ((was & WAITING) != 0U)
		ca::sys::futex_wake(state_of(guard), ca::limits<ca::u32>::max());
}

[[noreturn, gnu::cold, gnu::noinline]] static auto recursive_initialization(ca::i64* const guard) noexcept -> void {

	settle(guard, 0U);
	ca::trap("recursive initialization of a static");
}

[[noreturn, gnu::cold, gnu::noinline]] static auto out_of_memory(void) noexcept -> void {
	ca::trap("operator new: out of memory");
}

static auto allocate(const ca::usz size) noexcept -> void* {

	void* const block = malloc(size);
	if (block == nullptr) [[unlikely]]
		out_of_memory();
	return block;
}

static auto allocate(const ca::usz size, const std::align_val_t alignment) noexcept -> void* { // no-std: ignore

	void* block = nullptr;
	if (posix_memalign(&block, static_cast<ca::usz>(alignment), size) != 0) [[unlikely]]
		out_of_memory();
	return block;
}

extern "C" {

	auto __cxa_guard_acquire(ca::i64* const guard) noexcept -> int { // ns-leak: ignore

		const ca::atomic_ref<ca::u32> state = state_of(guard);
		const ca::u32 self = thread_id();
		for (;;) {
			ca::u32 seen = state.load<ca::memory_order::acquire>();
			if ((seen & DONE) != 0U)
				return 0;
			if (seen == 0U) {
				if (state.compare_exchange_strong<ca::memory_order::acquire>(seen, PENDING)) {
					owner_of(guard).store<ca::memory_order::relaxed>(self);
					return 1;
				}
				continue;
			}
			if (owner_of(guard).load<ca::memory_order::relaxed>() == self) [[unlikely]]
				recursive_initialization(guard);
			if ((seen & WAITING) == 0U && !state.compare_exchange_strong<ca::memory_order::relaxed>(seen, seen | WAITING))
				continue;
			ca::sys::futex_wait(state, seen | WAITING);
		}
	}

	auto __cxa_guard_release(ca::i64* const guard) noexcept -> void { // ns-leak: ignore
		settle(guard, DONE);
	}

	auto __cxa_guard_abort(ca::i64* const guard) noexcept -> void { // ns-leak: ignore
		settle(guard, 0U);
	}

	[[noreturn, gnu::cold]] auto __cxa_pure_virtual(void) noexcept -> void { // ns-leak: ignore
		ca::trap("pure virtual function called");
	}

	[[noreturn, gnu::cold]] auto __cxa_deleted_virtual(void) noexcept -> void { // ns-leak: ignore
		ca::trap("deleted virtual function called");
	}

} // extern "C"

auto operator new(const ca::usz size) -> void* { // ns-leak, noexcept: ignore
	return allocate(size);
}

auto operator new[](const ca::usz size) -> void* { // ns-leak, noexcept: ignore
	return allocate(size);
}

auto operator new(const ca::usz size, const std::align_val_t alignment) -> void* { // ns-leak, noexcept, no-std: ignore
	return allocate(size, alignment);
}

auto operator new[](const ca::usz size, const std::align_val_t alignment) -> void* { // ns-leak, noexcept, no-std: ignore
	return allocate(size, alignment);
}

auto operator delete(void* const block) noexcept -> void { // ns-leak: ignore
	free(block);
}

auto operator delete[](void* const block) noexcept -> void { // ns-leak: ignore
	free(block);
}

auto operator delete(void* const block, ca::usz) noexcept -> void { // ns-leak: ignore
	free(block);
}

auto operator delete[](void* const block, ca::usz) noexcept -> void { // ns-leak: ignore
	free(block);
}

auto operator delete(void* const block, std::align_val_t) noexcept -> void { // ns-leak, no-std: ignore
	free(block);
}

auto operator delete[](void* const block, std::align_val_t) noexcept -> void { // ns-leak, no-std: ignore
	free(block);
}

auto operator delete(void* const block, ca::usz, std::align_val_t) noexcept -> void { // ns-leak, no-std: ignore
	free(block);
}

auto operator delete[](void* const block, ca::usz, std::align_val_t) noexcept -> void { // ns-leak, no-std: ignore
	free(block);
}

#endif
