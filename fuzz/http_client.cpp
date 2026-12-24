// ca::http::h1_client_engine on an arbitrary peer: received whole or in pieces of any size, it
// reports the same responses, bodies and failures; every field it gives is clean; no body goes past
// its limit; and it ends, taking another request only when nothing is left of the last one. ASan and
// UBSan watch its buffers.
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/format/format_append.hpp"
#include "5-collections/http/h1_client_engine.hpp"
#include "5-collections/string/str.hpp"
#include "fuzz/fuzz.hpp"

namespace {

	constexpr ca::usz MAX_BODY = 300U;

	auto add(ca::str& log, const ca::sv::str text) noexcept -> void {
		fuzz::require(static_cast<bool>(log.append(text)), "append");
	}

	/* One request after another while the connection takes them, the peer's bytes being left. */
	auto play(ca::sv::str left, const ca::usz step, const ca::u8 bits, ca::str& log) noexcept -> void {

		auto engine = ca::http::h1_client_engine<>::make({.max_head = 128U, .max_fields = 4U, .max_body = MAX_BODY, .input_buffer = 64U, .output_buffer = 512U});
		fuzz::require(static_cast<bool>(engine), "make");
		const bool head = (bits & 1U) != 0U;
		auto stream = engine->begin(head ? "HEAD" : "GET", "/", "h", {}, 0U);
		fuzz::require(stream && engine->finish(*stream), "begin");
		engine->sent(engine->output().size());
		bool ended = false;
		bool answered = false;
		ca::usz body = 0U;
		ca::usz rounds = 0U;
		for (bool over = false; !over;) {
			fuzz::require(++rounds < 100000U, "a connection that never ends");
			auto event = engine->next_event();
			if (!event) {
				fuzz::require(static_cast<bool>(ca::format_append(log, "failed {};", event.error().code())), "append");
				fuzz::require(engine->is_finished(), "a failure that leaves the connection open");
				break;
			}
			if (*event) {
				const ca::http::response_event& e = **event;
				switch (e.kind()) {
				case ca::http::response_event_kind::response:
					fuzz::require(!answered && e.response().status() >= 200U && e.response().status() <= 999U, "an unexpected response");
					answered = true;
					fuzz::require(static_cast<bool>(ca::format_append(log, "{}", e.response().status())), "append");
					for (const ca::http::field& f : e.response().fields()) {
						fuzz::require(!f.name().empty() && !f.value().contains('\r') && !f.value().contains('\n') && !f.value().contains('\0'), "a dirty field");
						add(log, "|");
						add(log, f.name());
						add(log, "=");
						add(log, f.value());
					}
					add(log, ":");
					break;
				case ca::http::response_event_kind::body:
					fuzz::require(answered && !head && !e.body().empty(), "an unexpected body");
					body += e.body().size();
					fuzz::require(body <= MAX_BODY, "a body over the limit");
					add(log, ca::sv::str{reinterpret_cast<const char*>(e.body().data()), e.body().size()});
					fuzz::require(static_cast<bool>(engine->consume(e.stream(), e.body().size())), "consume");
					break;
				case ca::http::response_event_kind::end:
					fuzz::require(answered, "an end without a response");
					add(log, ";");
					over = true;
					break;
				}
				continue;
			}
			const ca::usz taken = engine->receive(left.prefix(step));
			left = left.without_prefix(taken);
			fuzz::require(taken != 0U || left.empty(), "stuck with input left");
			if (left.empty() && !ended) {
				engine->receive_end();
				ended = true;
			}
		}
		fuzz::require(engine->is_ready() != engine->is_finished(), "neither ready nor finished");
		fuzz::require(static_cast<bool>(engine->cleanup()), "cleanup");
	}

} // namespace

extern "C" auto LLVMFuzzerTestOneInput(const ca::u8* const data, const ca::usz size) -> int {

	fuzz::input in{data, size};
	const ca::u8 bits = in.take<ca::u8>();
	const ca::usz step = 1U + in.below(40U);
	const ca::span<const ca::u8> rest = in.rest();
	const ca::sv::str input{reinterpret_cast<const char*>(rest.data()), rest.size()};

	ca::str logs[2]{};
	play(input, input.size() + 1U, bits, logs[0]);
	play(input, step, bits, logs[1]);
	fuzz::require(logs[0].view() == logs[1].view(), "events depend on how the input was split");
	fuzz::require(logs[0].cleanup() && logs[1].cleanup(), "cleanup");
	return 0;
}
