#include "1-primitives/debug/recovery.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/launder.hpp"
#include "1-primitives/numeric/add_overflow.hpp"
#include "1-primitives/numeric/mul_overflow.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/executor/impl/work_access.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "6-resources/thread/impl/pool_core.hpp"


static_assert(alignof(ca::sys::thread) <= alignof(ca::impl::pool_core));

static constinit thread_local const ca::impl::pool_core* current_pool{nullptr};

static constinit ca::impl::pool_core threadless{0U}; // file-state: ignore

static auto run_isolated(ca::work& item) noexcept -> void {

	ca::impl::recovery* const outer = ca::exchange(ca::impl::current_recovery, nullptr);
	item.run();
	ca::impl::current_recovery = outer;
}


// -- LIFECYCLE --------------------------------------------------------------

[[nodiscard]] auto ca::impl::pool_core::here(void) noexcept -> self& {
	return threadless;
}

[[nodiscard]] auto ca::impl::pool_core::open(const ca::usz stack_size) noexcept -> ca::result<void> {

	while (_size != _capacity) {
		auto started = ca::sys::thread::make(&self::_work, this, stack_size);
		if (!started) [[unlikely]] {
			static_cast<void>(this->close(nullptr));
			return started.propagate();
		}
		ca::construct_at(this->_threads() + _size, ca::move(*started));
		++_size;
	}
	return {};
}

[[nodiscard]] auto ca::impl::pool_core::close(ca::work* const last) noexcept -> ca::result<void> {

	_mutex.lock();
	   _last = last;
	_closing = true;
	_mutex.unlock();
	_changed.notify_all();
	ca::result<void> closed{};
	for (ca::usz i = 0U; i < _size; ++i) {
		auto joined = ca::launder(this->_threads() + i)->join();
		if (!joined && closed) [[unlikely]]
			closed = joined;
	}
	return closed;
}


// -- ACCESSORS --------------------------------------------------------------

[[nodiscard]] auto ca::impl::pool_core::block_overflows(ca::usz& bytes, const ca::usz threads) noexcept -> bool {
	return ca::mul_overflow(bytes, threads, sizeof(ca::sys::thread)) || ca::add_overflow(bytes, bytes, sizeof(self));
}

[[nodiscard]] auto ca::impl::pool_core::block_size(void) const noexcept -> ca::usz {
	return sizeof(self) + _capacity * sizeof(ca::sys::thread);
}

[[nodiscard]] auto ca::impl::pool_core::is_worker_of(const self* const pool) noexcept -> bool {
	return current_pool == pool;
}

[[nodiscard]] auto ca::impl::pool_core::queued(void) noexcept -> ca::usz {

	_mutex.lock();
	const ca::usz waiting = _queue.size();
	_mutex.unlock();
	return waiting;
}

[[nodiscard]] auto ca::impl::pool_core::_threads(void) noexcept -> ca::sys::thread* {
	return reinterpret_cast<ca::sys::thread*>(this + 1);
}


// -- WORK -------------------------------------------------------------------

auto ca::impl::pool_core::post(ca::work& item) noexcept -> void {

	if (!item.mark_posted())
		return;
	if (_capacity == 0U) {
		run_isolated(item);
		return;
	}
	_mutex.lock();
	_queue.push(item);
	_mutex.unlock();
	_changed.notify_one();
}

[[nodiscard]] auto ca::impl::pool_core::help(ca::work& item) noexcept -> bool {

	_mutex.lock();
	const bool taken = _queue.remove(item);
	_mutex.unlock();
	if (!taken)
		return false;
	run_isolated(item);
	return true;
}

[[nodiscard]] auto ca::impl::pool_core::withdraw(ca::work& item) noexcept -> bool {

	_mutex.lock();
	const bool taken = _queue.remove(item);
	if (taken)
		ca::impl::work_access::withdraw(item);
	_mutex.unlock();
	return taken;
}

auto ca::impl::pool_core::cancel(void) noexcept -> ca::usz {

	const ca::usz waiting = this->queued();
	ca::usz canceled = 0U;
	while (canceled != waiting) {
		_mutex.lock();
		auto item = _queue.pop();
		_mutex.unlock();
		if (!item)
			break;
		item->cancel();
		++canceled;
	}
	return canceled;
}

auto ca::impl::pool_core::_work(void* const argument) noexcept -> void {

	self& pool = *static_cast<self*>(argument);
	current_pool = &pool;
	for (;;) {
		pool._mutex.lock();
		pool._changed.wait(pool._mutex, [&pool](void) noexcept -> bool {
			return pool._queue.size() != 0U || pool._closing;
		});
		auto next = pool._queue.pop();
		ca::work* const item = next ? &*next : ca::exchange(pool._last, nullptr);
		pool._mutex.unlock();
		if (item == nullptr)
			return;
		item->run();
	}
}
