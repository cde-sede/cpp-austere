// expect: exit 0
// link: both
#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/sync/stop_source.hpp"
#include "3-system/thread/yield.hpp"
#include "3-system/trace/fail.hpp"
#include "3-system/trace/of.hpp"
#include "6-resources/thread/fresh.hpp"
#include "6-resources/thread/inlined.hpp"
#include "6-resources/thread/start.hpp"
#include "6-resources/thread/thread_pool.hpp"

static auto until_stopped(const ca::stop_token stop) noexcept -> ca::result<void> {
	while (!stop.requested())
		ca::sys::yield();
	return ca::trace::fail(ca::errc::canceled, "stopped");
}

static auto source(void) noexcept -> int {
	ca::stop_source source{};
	const ca::stop_token token = source.token();
	if (token.requested() || source.requested() || ca::stop_token{}.requested())
		return 1;
	if (!source.request_stop() || source.request_stop() || !token.requested())
		return 2;
	source.reset();
	return token.requested() ? 3 : 0;
}

static auto owners(void) noexcept -> int {
	auto thread = ca::threads::start(&until_stopped);
	static_assert(ca::is_same<decltype(thread), ca::result<ca::thread<void>>>);
	if (!thread || thread->is_finished() || !thread->request_stop() || thread->request_stop())
		return 11;
	auto ended = thread->join();
	if (ended || ended.error() != ca::errc::canceled || thread->request_stop())
		return 12;

	auto either = ca::threads::start([](auto... stop) noexcept { return static_cast<int>(sizeof...(stop)); });
	if (!either)
		return 13;
	auto arguments = either->join();
	if (!arguments || *arguments != 0)
		return 14;

	auto pool = ca::thread_pool<>::make(1U);
	if (!pool)
		return 15;
	auto running = pool->start(&until_stopped);
	auto waiting = pool->start([](const ca::stop_token stop) noexcept { return stop.requested(); });
	if (!running || !waiting || !waiting->request_stop() || !running->request_stop())
		return 16;
	auto stopped = running->join();
	auto told = waiting->join();
	if (stopped || stopped.error() != ca::errc::canceled || !told || !*told || running->request_stop())
		return 17;
	return pool->cleanup() ? 0 : 18;
}

template <typename L>
static auto group(L& launcher, const int base) noexcept -> int {
	auto asked = launcher.scope([](auto& members) noexcept -> ca::result<void> {
		for (int i = 0; i < 2; ++i) {
			auto started = members.start(&until_stopped);
			if (!started)
				return started;
		}
		if (members.stop_token().requested() || !members.request_stop() || !members.stop_token().requested())
			return ca::failure{ca::errc::io_error};
		return members.start([](const ca::stop_token stop) noexcept -> ca::result<void> {
			return stop.requested() ? ca::result<void>{} : ca::result<void>{ca::failure{ca::errc::io_error}};
		});
	});
	if (asked || asked.error() != ca::errc::canceled || ca::trace::of(asked.error()).frames().size() != 1U)
		return base + 1;

	auto sibling = launcher.scope([](auto& members) noexcept -> ca::result<void> {
		auto first = members.start(&until_stopped);
		auto second = members.start([](void) noexcept -> ca::result<void> { return ca::trace::fail(ca::errc::no_entry, "the cause"); });
		auto third = members.start(&until_stopped);
		return first && second && third ? ca::result<void>{} : ca::result<void>{ca::failure{ca::errc::io_error}};
	});
	if (sibling || sibling.error() != ca::errc::no_entry || ca::trace::of(sibling.error()).frames()[0].message() != ca::sv::str{"the cause"})
		return base + 2;

	auto body = launcher.scope([](auto& members) noexcept {
		members.start(&until_stopped).raise();
		ca::trap("body");
	});
	if (body || body.error() != ca::errc::not_recoverable)
		return base + 3;
	return 0;
}

static auto groups(void) noexcept -> int {
	if (const int status = group(ca::threads::fresh, 20); status != 0)
		return status;
	auto pool = ca::thread_pool<>::make(2U);
	if (!pool)
		return 30;
	if (const int status = group(*pool, 30); status != 0)
		return status;

	ca::thread_scope<> reused{};
	if (!reused.start(&until_stopped) || !reused.request_stop() || reused.join() || reused.stop_token().requested())
		return 34;
	auto fresh = reused.start([](const ca::stop_token stop) noexcept -> ca::result<void> {
		return stop.requested() ? ca::result<void>{ca::failure{ca::errc::io_error}} : ca::result<void>{};
	});
	return fresh && reused.join() && pool->cleanup() ? 0 : 35;
}

auto main(void) -> int {
	for (auto* const part : {&source, &owners, &groups})
		if (const int status = part(); status != 0)
			return status;
	return 0;
}
