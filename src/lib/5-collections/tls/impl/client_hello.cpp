#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/failure.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/impl/alert_codes.hpp"
#include "5-collections/tls/impl/byte_reader.hpp"
#include "5-collections/tls/impl/client_hello.hpp"


namespace {

	constexpr ca::u32 SUPPORTED_GROUPS = 10U;
	constexpr ca::u32 SIGNATURE_ALGORITHMS = 13U;
	constexpr ca::u32 APPLICATION_PROTOCOLS = 16U;
	constexpr ca::u32 PRE_SHARED_KEY = 41U;
	constexpr ca::u32 EARLY_DATA = 42U;
	constexpr ca::u32 SUPPORTED_VERSIONS = 43U;
	constexpr ca::u32 KEY_SHARE = 51U;
	constexpr ca::u32 TLS_1_3 = 0x0304U;
	constexpr ca::usz MAX_EXTENSIONS = 64U;

	[[nodiscard]] auto refused(const ca::tls::alert alert) noexcept -> ca::failure<ca::error> {
		return ca::failure{ca::tls::impl::alert_error(alert)};
	}

	/* Extensions seen, few enough to look through. */
	struct seen_types final {
			using self = seen_types;

			ca::u32 _types[MAX_EXTENSIONS];
			ca::usz _count{0U};

			/* False when type was there, or there are too many. */
			[[nodiscard]] auto add(const ca::u32 type) noexcept -> bool {

				for (ca::usz i = 0U; i < _count; ++i)
					if (_types[i] == type)
						return false;
				if (_count == MAX_EXTENSIONS)
					return false;
				_types[_count++] = type;
				return true;
			}
	}; // struct seen_types

	/* The one list an extension is, its size over size bytes; malformed unless it fills it. */
	[[nodiscard]] auto only_list(const ca::span<const ca::byte> extension, const ca::usz size, bool& malformed) noexcept -> ca::span<const ca::byte> {

		ca::tls::impl::byte_reader reader{extension};
		const ca::span<const ca::byte> list = reader.vector(size);
		malformed = malformed || !reader.is_whole() || !reader.empty();
		return list;
	}

} // namespace


[[nodiscard]] auto ca::tls::impl::lists(const ca::span<const ca::byte> list, const ca::u32 value) noexcept -> bool {

	ca::tls::impl::byte_reader reader{list};
	while (!reader.empty())
		if (reader.number(2U) == value && reader.is_whole())
			return true;
	return false;
}

[[nodiscard]] auto ca::tls::impl::read_client_hello(const ca::span<const ca::byte> body) noexcept -> ca::result<ca::tls::impl::client_hello> {

	ca::tls::impl::client_hello hello{};
	ca::tls::impl::byte_reader reader{body};
	(void)reader.take(2U + 32U);
	hello._session = reader.vector(1U);
	hello._ciphers = reader.vector(2U);
	const ca::span<const ca::byte> compressions = reader.vector(1U);
	const bool has_extensions = !reader.empty();
	const ca::span<const ca::byte> all = reader.vector(has_extensions ? 2U : 0U);
	if (!reader.is_whole() || !reader.empty() || hello._session.size() > 32U || hello._ciphers.size() % 2U != 0U)
		return refused(ca::tls::alert::decode_error);

	ca::tls::impl::byte_reader extensions{all};
	seen_types seen{};
	ca::span<const ca::byte> versions{};
	bool malformed = false;
	bool last = false;
	while (!extensions.empty()) {
		const ca::u32 type = extensions.number(2U);
		const ca::span<const ca::byte> extension = extensions.vector(2U);
		if (!extensions.is_whole())
			return refused(ca::tls::alert::decode_error);
		if (last || !seen.add(type))
			return refused(ca::tls::alert::illegal_parameter);
		switch (type) {
		case SUPPORTED_GROUPS:
			hello._groups = only_list(extension, 2U, malformed);
			break;
		case SIGNATURE_ALGORITHMS:
			hello._schemes = only_list(extension, 2U, malformed);
			break;
		case APPLICATION_PROTOCOLS:
			hello._protocols = only_list(extension, 2U, malformed);
			malformed = malformed || hello._protocols.empty();
			break;
		case SUPPORTED_VERSIONS:
			versions = only_list(extension, 1U, malformed);
			break;
		case KEY_SHARE:
			hello._shares = only_list(extension, 2U, malformed);
			hello._has_shares = true;
			break;
		case EARLY_DATA:
			hello._early_data = true;
			break;
		case PRE_SHARED_KEY:
			last = true;
			break;
		default:
			break;
		}
	}
	if (malformed)
		return refused(ca::tls::alert::decode_error);
	if (!ca::tls::impl::lists(versions, TLS_1_3))
		return refused(ca::tls::alert::protocol_version);
	if (compressions.size() != 1U || compressions[0U] != 0U)
		return refused(ca::tls::alert::illegal_parameter);
	if (hello._groups.empty() || hello._schemes.empty() || !hello._has_shares)
		return refused(ca::tls::alert::missing_extension);
	return hello;
}
