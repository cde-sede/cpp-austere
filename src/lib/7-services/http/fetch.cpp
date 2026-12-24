#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "3-system/error/errc.hpp"
#include "6-resources/io/reactor.hpp"
#include "7-services/http/buffered_call.hpp"
#include "7-services/http/client.hpp"
#include "7-services/http/fetch.hpp"


namespace {

	using reply_type = ca::result<ca::http::reply<>>;

	/* Where the one call of a fetch leaves its outcome. */
	struct receiver final {

			using self = receiver;

			ca::optional<reply_type> _outcome;

			auto operator()(reply_type& outcome) noexcept -> void {
				_outcome.emplace(ca::move(outcome));
			}

	}; // struct receiver

	[[nodiscard]] auto fetch_on(ca::io::reactor& reactor, const ca::sys::ipv4_endpoint endpoint, const ca::http::outgoing_request& request, const ca::http::client_options& options, receiver& got) noexcept -> ca::result<void> {

		auto client = ca::http::client<ca::http::buffered_call<receiver>>::make(reactor, options);
		if (!client) [[unlikely]]
			return client.propagate();
		const auto started = client->start(endpoint, request, {&got, options.limits.max_body});
		client->drain();
		const ca::result<void> ran = started ? reactor.run() : ca::result<void>{started.propagate()};
		const ca::result<void> cleaned = client->cleanup();
		return ran ? cleaned : ran;
	}

} // namespace


[[nodiscard]] auto ca::http::fetch(const ca::sys::ipv4_endpoint endpoint, const ca::http::outgoing_request& request, const ca::http::client_options& options) noexcept -> ca::result<ca::http::reply<>> {

	auto reactor = ca::io::reactor::make();
	if (!reactor) [[unlikely]]
		return reactor.propagate();
	receiver got{ca::nullopt};
	const auto done = fetch_on(*reactor, endpoint, request, options, got);
	(void)reactor->cleanup();
	if (!got._outcome) [[unlikely]]
		return ca::failure{done ? ca::errc::not_recoverable : done.error()};
	return ca::move(*got._outcome);
}
