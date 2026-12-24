#include "1-primitives/memory/construct_at.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/h1_memory.hpp"


namespace {

	constexpr ca::usz MAX_PART = 1U << 30U;
	constexpr ca::usz MAX_STREAMS = 1U << 20U;

	template <typename Core>
	[[nodiscard]] auto core_over(void* const memory, const ca::http::engine_limits& limits) noexcept -> Core {

		ca::http::field* const fields = static_cast<ca::http::field*>(memory);
		for (ca::usz i = 0U; i < limits.max_fields; ++i)
			ca::construct_at(fields + i);
		char* const input = reinterpret_cast<char*>(fields + limits.max_fields);
		return Core{input, input + limits.max_head + limits.input_buffer, fields, limits};
	}

} // namespace


[[nodiscard]] auto ca::http::impl::are_usable(const ca::http::engine_limits& limits) noexcept -> bool {
	return limits.max_head >= 64U && limits.max_head <= MAX_PART && limits.input_buffer >= 64U && limits.input_buffer <= MAX_PART
		&& limits.output_buffer >= 512U && limits.output_buffer <= MAX_PART && limits.max_fields != 0U && limits.max_fields <= MAX_PART / sizeof(ca::http::field)
		&& limits.max_streams != 0U && limits.max_streams <= MAX_STREAMS && limits.stream_buffer >= 64U && limits.stream_buffer <= MAX_PART;
}

[[nodiscard]] auto ca::http::impl::h1_memory(const ca::http::engine_limits& limits) noexcept -> ca::usz {
	return limits.max_fields * sizeof(ca::http::field) + limits.max_head + limits.input_buffer + limits.output_buffer;
}

[[nodiscard]] auto ca::http::impl::h1_core_over(void* const memory, const ca::http::engine_limits& limits) noexcept -> ca::http::impl::h1_core {
	return core_over<ca::http::impl::h1_core>(memory, limits);
}

[[nodiscard]] auto ca::http::impl::h1_client_core_over(void* const memory, const ca::http::engine_limits& limits) noexcept -> ca::http::impl::h1_client_core {
	return core_over<ca::http::impl::h1_client_core>(memory, limits);
}
