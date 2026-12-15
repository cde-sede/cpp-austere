// expect: exit 0
// link: both
// Coroutines over ca's std::coroutine_traits and std::coroutine_handle: a generator through
// promise(), from_promise and the conversion to coroutine_handle<>, symmetric transfer from
// await_suspend, suspend_never, frames from the promise's operator new, and the object of
// get_return_object_on_allocation_failure when it returns null.
#include "ca/coroutine.hpp"
#include "ca/integers.hpp"

alignas(16) static unsigned char frames[4096];
static ca::usz used = 0U;
static ca::usz limit = sizeof(frames);
static int freed = 0;

struct frame_memory {
	static auto operator new(const ca::usz size) noexcept -> void* {

		if (limit - used < size)
			return nullptr;
		void* const frame = frames + used;
		used += (size + 15U) & ~ca::usz{15U};
		return frame;
	}

	static auto operator delete(void*, ca::usz) noexcept -> void {
		++freed;
	}
};

template <typename Self>
struct lazy {
	struct promise_type final : frame_memory {
		int _value = 0;

		static auto get_return_object_on_allocation_failure(void) noexcept -> Self {
			return Self{};
		}

		auto get_return_object(void) noexcept -> Self {
			return Self{ca::coroutine_handle<promise_type>::from_promise(*this)};
		}

		auto initial_suspend(void) noexcept -> ca::suspend_always {
			return {};
		}

		auto final_suspend(void) noexcept -> ca::suspend_always {
			return {};
		}

		auto yield_value(const int value) noexcept -> ca::suspend_always {
			_value = value;
			return {};
		}

		auto return_void(void) noexcept -> void {
		}

		auto unhandled_exception(void) noexcept -> void {
		}
	};

	ca::coroutine_handle<promise_type> _handle;
};

struct numbers final : lazy<numbers> {
};

struct task final : lazy<task> {
};

struct handoff final {
	ca::coroutine_handle<> _next;

	auto await_ready(void) const noexcept -> bool {
		return false;
	}

	auto await_suspend(const ca::coroutine_handle<>) const noexcept -> ca::coroutine_handle<> {
		return _next;
	}

	auto await_resume(void) const noexcept -> void {
	}
};

static int steps = 0;

static auto multiples(const int count, const int step) -> numbers {
	for (int i = 1; i <= count; ++i)
		co_yield i * step;
}

static auto second(void) -> task {
	steps += 10;
	co_await ca::suspend_never{};
	steps += 10;
}

static auto first(const ca::coroutine_handle<> next) -> task {
	++steps;
	co_await handoff{next};
	++steps;
}

auto main(void) -> int {

	const numbers sequence = multiples(4, 5);
	if (!sequence._handle || sequence._handle.done())
		return 1;
	int total = 0;
	for (sequence._handle.resume(); !sequence._handle.done(); sequence._handle.resume())
		total += sequence._handle.promise()._value;
	if (total != 50)
		return 2;
	using handle = ca::coroutine_handle<numbers::promise_type>;
	if (handle::from_promise(sequence._handle.promise()) != sequence._handle)
		return 3;
	const ca::coroutine_handle<> any = sequence._handle;
	if (any.address() != sequence._handle.address() || !any.done() || handle::from_address(any.address()) != sequence._handle)
		return 4;
	sequence._handle.destroy();

	const task b = second();
	const task a = first(b._handle);
	a._handle.resume();
	if (steps != 21 || !b._handle.done() || a._handle.done())
		return 5;
	a._handle.resume();
	if (steps != 22 || !a._handle.done())
		return 6;
	a._handle.destroy();
	b._handle.destroy();

	limit = used;
	const numbers none = multiples(1, 1);
	if (none._handle || ca::coroutine_handle<>{} != nullptr || freed != 3)
		return 7;
	return 0;
}
