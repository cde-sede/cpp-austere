#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/debug/recovery.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/launder.hpp"
#include "1-primitives/numeric/max.hpp"
#include "1-primitives/numeric/min.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/executor/work_item.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/sync/mutex.hpp"
#include "3-system/trace/import.hpp"
#include "3-system/trace/snapshot.hpp"
#include "4-lifecycle/impl/run_context.hpp"
#include "4-lifecycle/outcome.hpp"
#include "6-resources/parallel/impl/run_chunks.hpp"


// -- CHUNK LOOP -------------------------------------------------------------

namespace {

	constexpr ca::usz CHUNKS_PER_THREAD = 8U;

	constexpr ca::usz MAX_HELPERS = 128U;

	class chunk_loop final {


		private:

			// -- private types ----------------------------------------------

			using self = chunk_loop;


			// -- private members --------------------------------------------

			ca::impl::chunk_body _body;
			ca::usz _count;
			ca::usz _size;
			ca::usz _chunks;
			ca::atomic<ca::usz> _next;
			ca::atomic<bool> _stopped;
			ca::latch _helping;
			ca::mutex _mutex;
			ca::usz _failed_at;
			ca::optional<ca::trace::snapshot> _failure;


		public:

			// -- public lifecycle -------------------------------------------

			chunk_loop(const ca::impl::chunk_body body, const ca::usz count, const ca::usz size, const ca::u32 helpers) noexcept
			: _body{body}, _count{count}, _size{size}, _chunks{ca::impl::chunk_count(count, size)}, _next{0U}, _stopped{false}, _helping{helpers}, _mutex{}, _failed_at{0U}, _failure{} {
			}

			chunk_loop(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- methods ----------------------------------------------------

			auto run(void) noexcept -> void {

				ca::impl::recovery* const outer = ca::exchange(ca::impl::current_recovery, nullptr);
				ca::usz chunk = 0U;
				auto enter = [this, &chunk](void) noexcept -> ca::result<void> {
					return this->_take_chunks(chunk);
				};
				auto leave = [this, &chunk](const ca::error* const error, ca::outcome) noexcept -> void {
					if (error != nullptr)
						this->_fail(chunk, *error);
				};
				ca::impl::takes_every_trap handles{};
				static_cast<void>(ca::impl::run_context<ca::error>(handles, enter, leave));
				ca::impl::current_recovery = outer;
			}

			/* @DOC The loop may be gone once the last helper has called this. */
			auto helper_left(void) noexcept -> void {
				_helping.count_down();
			}

			[[nodiscard]] auto wait(void) noexcept -> ca::result<void> {

				_helping.wait();
				if (!_failure)
					return {};
				return ca::failure{ca::trace::import(_failure->record())};
			}


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _take_chunks(ca::usz& chunk) noexcept -> ca::result<void> {

				while (!_stopped.load<ca::memory_order::relaxed>()) {
					chunk = _next.fetch_add<ca::memory_order::relaxed>(1U);
					if (chunk >= _chunks)
						break;
					const ca::usz first = chunk * _size;
					const auto ran = _body._run(_body._context, chunk, first, first + ca::min(_size, _count - first));
					if (!ran) [[unlikely]]
						return ran;
				}
				return {};
			}

			auto _fail(const ca::usz chunk, const ca::error error) noexcept -> void {

				_stopped.store<ca::memory_order::relaxed>(true);
				_mutex.lock();
				if (!_failure || chunk < _failed_at) {
					_failed_at = chunk;
					_failure.emplace(ca::trace::snapshot::of(error));
				}
				_mutex.unlock();
			}

	}; // class chunk_loop

	class chunk_helper final : public ca::work_item<chunk_helper> {


		private:

			// -- private types ----------------------------------------------

			using self = chunk_helper;


			// -- private members --------------------------------------------

			chunk_loop* _loop;


		public:

			// -- public lifecycle -------------------------------------------

			explicit chunk_helper(chunk_loop& loop) noexcept
			: _loop{&loop} {
			}


			// -- methods ----------------------------------------------------

			auto on_run(void) noexcept -> void {

				_loop->run();
				_loop->helper_left();
			}

			auto on_canceled(void) noexcept -> void {
				_loop->helper_left();
			}

	}; // class chunk_helper

} // namespace


// -- RUN CHUNKS -------------------------------------------------------------

[[nodiscard]] auto ca::impl::chunk_size(const ca::impl::pool_core* const pool, const ca::usz count, const ca::usz grain) noexcept -> ca::usz {

	const ca::usz threads = pool == nullptr ? 1U : pool->size() + 1U;
	const ca::usz even = ca::impl::chunk_count(count, threads * CHUNKS_PER_THREAD);
	return ca::max(ca::max(grain, even), ca::usz{1U});
}

[[nodiscard]] auto ca::impl::run_chunks(ca::impl::pool_core* const pool, const ca::usz count, const ca::usz size, const ca::impl::chunk_body body) noexcept -> ca::result<void> {

	if (pool == nullptr) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	if (count == 0U)
		return {};
	const ca::usz wanted = ca::min(ca::min(pool->size(), ca::impl::chunk_count(count, size) - 1U), MAX_HELPERS);
	chunk_loop loop{body, count, size, static_cast<ca::u32>(wanted)};
	alignas(chunk_helper) ca::byte storage[MAX_HELPERS * sizeof(chunk_helper)];
	chunk_helper* const helpers = reinterpret_cast<chunk_helper*>(storage);
	for (ca::usz i = 0U; i < wanted; ++i)
		pool->post(*ca::construct_at(helpers + i, loop));
	loop.run();
	for (ca::usz i = 0U; i < wanted; ++i)
		if (pool->withdraw(*ca::launder(helpers + i)))
			loop.helper_left();
	return loop.wait();
}
