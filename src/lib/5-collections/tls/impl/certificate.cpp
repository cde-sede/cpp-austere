#include "5-collections/tls/impl/certificate.hpp"
#include "5-collections/tls/impl/der_reader.hpp"
#include "5-collections/tls/impl/ecdsa.hpp"
#include "5-collections/tls/impl/ed25519.hpp"
#include "5-collections/tls/impl/rsa.hpp"
#include "5-collections/tls/impl/sha256.hpp"
#include "5-collections/tls/impl/sha512.hpp"


namespace {

	using reader = ca::tls::impl::der_reader;
	 using bytes = ca::span<const ca::byte>;

	constexpr ca::byte DER_NULL = 0x05U;
	constexpr ca::byte DER_FIRST = 0xa0U;
	constexpr ca::byte DER_SECOND = 0xa1U;
	constexpr ca::byte DER_FOURTH = 0xa3U;
	constexpr ca::byte UNIQUE_ISSUER = 0x81U;
	constexpr ca::byte UNIQUE_SUBJECT = 0x82U;
	constexpr ca::byte HOST = 0x82U;
	constexpr ca::byte ADDRESS = 0x87U;
	constexpr ca::byte MINIMUM = 0x80U;
	constexpr ca::byte MAXIMUM = 0x81U;

	constexpr ca::byte ECDSA[] = {0x2aU, 0x86U, 0x48U, 0xceU, 0x3dU, 0x04U, 0x03U};
	constexpr ca::byte RSA[] = {0x2aU, 0x86U, 0x48U, 0x86U, 0xf7U, 0x0dU, 0x01U, 0x01U};
	constexpr ca::byte ED25519[] = {0x2bU, 0x65U, 0x70U};
	constexpr ca::byte EC_KEY[] = {0x2aU, 0x86U, 0x48U, 0xceU, 0x3dU, 0x02U, 0x01U};
	constexpr ca::byte PRIME256V1[] = {0x2aU, 0x86U, 0x48U, 0xceU, 0x3dU, 0x03U, 0x01U, 0x07U};
	constexpr ca::byte SECP384R1[] = {0x2bU, 0x81U, 0x04U, 0x00U, 0x22U};
	constexpr ca::byte EXTENSION[] = {0x55U, 0x1dU};
	constexpr ca::byte SERVER[] = {0x2bU, 0x06U, 0x01U, 0x05U, 0x05U, 0x07U, 0x03U, 0x01U};

	/* The last byte of the names of extensions (id-ce): keyUsage, subjectAltName, basicConstraints,
	   nameConstraints, certificatePolicies, extKeyUsage. Policies are known in that no policy is
	   asked of a path here; what constrains them is not. */
	constexpr ca::byte USAGE = 15U;
	constexpr ca::byte NAMES = 17U;
	constexpr ca::byte CONSTRAINTS = 19U;
	constexpr ca::byte NAME_CONSTRAINTS = 30U;
	constexpr ca::byte POLICIES = 32U;
	constexpr ca::byte PURPOSES = 37U;

	[[nodiscard]] auto same(const bytes a, const bytes b) noexcept -> bool {

		if (a.size() != b.size())
			return false;
		for (ca::usz i = 0U; i < a.size(); ++i)
			if (a[i] != b[i])
				return false;
		return true;
	}

	template <ca::usz N>
	[[nodiscard]] auto begins(const bytes name, const ca::byte (&prefix)[N], const ca::usz more) noexcept -> bool {
		return name.size() == N + more && same(name.prefix(N), bytes{prefix, N});
	}

	[[nodiscard]] auto lower(const ca::byte c) noexcept -> ca::byte {
		return c >= 'A' && c <= 'Z' ? static_cast<ca::byte>(c + ('a' - 'A')) : c;
	}

	[[nodiscard]] auto same_text(const bytes a, const bytes b) noexcept -> bool {

		if (a.size() != b.size())
			return false;
		for (ca::usz i = 0U; i < a.size(); ++i)
			if (lower(a[i]) != lower(b[i]))
				return false;
		return true;
	}

	[[nodiscard]] auto text_of(const ca::sv::str text) noexcept -> bytes {
		return bytes{reinterpret_cast<const ca::byte*>(text.data()), text.size()};
	}

	/* The contents of a BIT STRING that is whole bytes. */
	[[nodiscard]] auto whole_bits(reader& from) noexcept -> bytes {

		const bytes bits = from.element(ca::tls::impl::DER_BIT_STRING);
		if (bits.empty() || bits[0U] != 0U)
			return {};
		return bits.without_prefix(1U);
	}

	/* How an AlgorithmIdentifier says a certificate is signed. */
	[[nodiscard]] auto signature_of(const bytes algorithm) noexcept -> ca::tls::impl::signature_kind {

		using kind = ca::tls::impl::signature_kind;
		reader fields{algorithm};
		const bytes name = fields.element(ca::tls::impl::DER_OBJECT);
		if (!fields.ok())
			return kind::unknown;
		if (begins(name, ECDSA, 1U) && fields.empty()) {
			switch (name[sizeof(ECDSA)]) {
			case 2U:
				return kind::ecdsa_sha256;
			case 3U:
				return kind::ecdsa_sha384;
			case 4U:
				return kind::ecdsa_sha512;
			default:
				return kind::unknown;
			}
		}
		if (begins(name, ED25519, 0U) && fields.empty())
			return kind::ed25519;
		if (!begins(name, RSA, 1U))
			return kind::unknown;
		if (!fields.empty() && (!fields.element(DER_NULL).empty() || !fields.ok() || !fields.empty()))
			return kind::unknown;
		switch (name[sizeof(RSA)]) {
		case 11U:
			return kind::rsa_sha256;
		case 12U:
			return kind::rsa_sha384;
		case 13U:
			return kind::rsa_sha512;
		default:
			return kind::unknown;
		}
	}

	/* Days from 1970-01-01 to a date of the Gregorian calendar. */
	[[nodiscard]] auto days_to(const ca::i64 year, const ca::i64 month, const ca::i64 day) noexcept -> ca::i64 {

		const ca::i64 y = month <= 2 ? year - 1 : year;
		const ca::i64 era = y / 400;
		const ca::i64 of_era = y - era * 400;
		const ca::i64 of_year = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
		return era * 146097 + of_era * 365 + of_era / 4 - of_era / 100 + of_year - 719468;
	}

	/* A UTCTime (YYMMDDHHMMSSZ, the years 1950 to 2049) or a GeneralizedTime (YYYYMMDDHHMMSSZ),
	   the only forms RFC 5280 4.1.2.5 has. */
	[[nodiscard]] auto read_time(reader& from, ca::i64& out) noexcept -> bool {

		const bool wide = from.next() == ca::tls::impl::DER_TIME;
		const bytes text = from.element(wide ? ca::tls::impl::DER_TIME : ca::tls::impl::DER_UTC_TIME);
		const ca::usz size = wide ? 15U : 13U;
		if (text.size() != size || text[size - 1U] != 'Z')
			return false;
		ca::i64 fields[7] = {};
		for (ca::usz i = 0U; i < size - 1U; ++i) {
			if (text[i] < '0' || text[i] > '9')
				return false;
			const ca::usz field = wide ? (i < 4U ? 0U : (i - 2U) / 2U) : i / 2U;
			fields[field] = fields[field] * 10 + (text[i] - '0');
		}
		const ca::i64 year = wide ? fields[0] : (fields[0] >= 50 ? 1900 + fields[0] : 2000 + fields[0]);
		if (fields[1] < 1 || fields[1] > 12 || fields[2] < 1 || fields[2] > 31 || fields[3] > 23 || fields[4] > 59 || fields[5] > 59)
			return false;
		out = ((days_to(year, fields[1], fields[2]) * 24 + fields[3]) * 60 + fields[4]) * 60 + fields[5];
		return true;
	}

	/* A SubjectPublicKeyInfo: the key when it is of a kind known here, well made; false when one
	   of those is not well made. */
	[[nodiscard]] auto read_key(const bytes info, ca::tls::impl::certificate& out) noexcept -> bool {

		using kind = ca::tls::impl::key_kind;
		reader fields{info};
		reader algorithm{fields.element(ca::tls::impl::DER_SEQUENCE)};
		const bytes name = algorithm.element(ca::tls::impl::DER_OBJECT);
		const bytes key = whole_bits(fields);
		if (!fields.ok() || !fields.empty() || !algorithm.ok() || key.empty())
			return false;
		out._key_kind = kind::unknown;
		     out._key = key;
		if (begins(name, EC_KEY, 0U)) {
			const bytes curve = algorithm.element(ca::tls::impl::DER_OBJECT);
			if (!algorithm.ok() || !algorithm.empty())
				return false;
			if (begins(curve, PRIME256V1, 0U) && key.size() == 65U)
				out._key_kind = kind::p256;
			else if (begins(curve, SECP384R1, 0U) && key.size() == 97U)
				out._key_kind = kind::p384;
		}
		else if (begins(name, ED25519, 0U)) {
			if (!algorithm.empty() || key.size() != 32U)
				return false;
			out._key_kind = kind::ed25519;
		}
		else if (begins(name, RSA, 1U) && name[sizeof(RSA)] == 1U) {
			reader pair{key};
			reader numbers{pair.element(ca::tls::impl::DER_SEQUENCE)};
			     out._key = numbers.positive();
			out._exponent = numbers.positive();
			if (!pair.ok() || !pair.empty() || !numbers.ok() || !numbers.empty())
				return false;
			out._key_kind = kind::rsa;
		}
		return true;
	}

	/* One extension's value into out; false when it is one known here and not well made. */
	[[nodiscard]] auto read_extension(const ca::byte which, const bytes value, ca::tls::impl::certificate& out) noexcept -> bool {

		reader outer{value};
		switch (which) {
		case USAGE: {
			const bytes bits = outer.element(ca::tls::impl::DER_BIT_STRING);
			if (bits.size() < 2U || bits[0U] > 7U)
				return false;
			out._has_usage = true;
			    out._usage = bits[1U];
			break;
		}
		case NAMES:
			out._names = outer.element(ca::tls::impl::DER_SEQUENCE);
			if (out._names.empty())
				return false;
			break;
		case CONSTRAINTS: {
			reader fields{outer.element(ca::tls::impl::DER_SEQUENCE)};
			out._has_constraints = true;
			if (fields.next() == ca::tls::impl::DER_BOOLEAN) {
				const bytes truth = fields.element(ca::tls::impl::DER_BOOLEAN);
				if (truth.size() != 1U || truth[0U] != 0xffU)
					return false;
				out._is_authority = true;
			}
			if (fields.next() == ca::tls::impl::DER_INTEGER) {
				const bytes limit = fields.positive();
				if (limit.size() > 2U)
					return false;
				out._has_path_limit = true;
				for (const ca::byte digit : limit)
					out._path_limit = out._path_limit << 8U | digit;
			}
			if (!fields.ok() || !fields.empty())
				return false;
			break;
		}
		case NAME_CONSTRAINTS: {
			reader fields{outer.element(ca::tls::impl::DER_SEQUENCE)};
			out._permitted = fields.maybe(DER_FIRST);
			 out._excluded = fields.maybe(DER_SECOND);
			if (!fields.ok() || !fields.empty() || (out._permitted.empty() && out._excluded.empty()))
				return false;
			break;
		}
		case PURPOSES: {
			reader list{outer.element(ca::tls::impl::DER_SEQUENCE)};
			out._has_purposes = true;
			while (list.ok() && !list.empty())
				out._serves = begins(list.element(ca::tls::impl::DER_OBJECT), SERVER, 0U) || out._serves;
			if (!list.ok())
				return false;
			break;
		}
		default:
			return true;
		}
		return outer.ok() && outer.empty();
	}

	/* The extensions; false for one that is there twice or not well made. */
	[[nodiscard]] auto read_extensions(const bytes list, ca::tls::impl::certificate& out) noexcept -> bool {

		reader outer{list};
		reader all{outer.element(ca::tls::impl::DER_SEQUENCE)};
		bool seen[256] = {};
		if (!outer.ok() || !outer.empty() || all.empty())
			return false;
		while (all.ok() && !all.empty()) {
			reader fields{all.element(ca::tls::impl::DER_SEQUENCE)};
			const bytes name = fields.element(ca::tls::impl::DER_OBJECT);
			bool critical = false;
			if (fields.next() == ca::tls::impl::DER_BOOLEAN) {
				const bytes truth = fields.element(ca::tls::impl::DER_BOOLEAN);
				if (truth.size() != 1U || truth[0U] != 0xffU)
					return false;
				critical = true;
			}
			const bytes value = fields.element(ca::tls::impl::DER_OCTET_STRING);
			if (!fields.ok() || !fields.empty())
				return false;
			if (!begins(name, EXTENSION, 1U)) {
				out._has_unknown_critical = out._has_unknown_critical || critical;
				continue;
			}
			const ca::byte which = name[sizeof(EXTENSION)];
			if (seen[which])
				return false;
			seen[which] = true;
			const bool known = which == USAGE || which == NAMES || which == CONSTRAINTS || which == NAME_CONSTRAINTS || which == PURPOSES;
			if (!known && which != POLICIES)
				out._has_unknown_critical = out._has_unknown_critical || critical;
			if (!read_extension(which, value, out))
				return false;
		}
		return all.ok();
	}

	/* Whether name is at or under base, a constraint on host names: nothing for every name, a
	   name for itself and what ends with a dot and it, a dot and a name for the latter only. */
	[[nodiscard]] auto is_under(const bytes name, const bytes base) noexcept -> bool {

		if (base.empty())
			return true;
		if (name.size() < base.size() || !same_text(name.without_prefix(name.size() - base.size()), base))
			return false;
		return name.size() == base.size() || base[0U] == '.' || name[name.size() - base.size() - 1U] == '.';
	}

	/* Whether address is in base, a constraint on addresses: an address and a mask of its size. */
	[[nodiscard]] auto is_within(const bytes address, const bytes base) noexcept -> bool {

		if (base.size() != 2U * address.size())
			return false;
		for (ca::usz i = 0U; i < address.size(); ++i)
			if (((address[i] ^ base[i]) & base[address.size() + i]) != 0U)
				return false;
		return true;
	}

	/* What a list of constraints says of a name of some form: whether any is of that form, and
	   whether any of those has the name. sound goes false for a list not well made. */
	struct found final {
			using self = found;

			bool _any;
			bool _has;
	}; // struct found

	/* excluding: a "*." name is had as well by a constraint under what follows its star, which
	   one of the names it stands for is in. */
	[[nodiscard]] auto find(const bytes list, const ca::byte form, const bytes name, const bool excluding, bool& sound) noexcept -> found {

		found result{false, false};
		reader all{list};
		while (all.ok() && !all.empty()) {
			reader fields{all.element(ca::tls::impl::DER_SEQUENCE)};
			const ca::byte kind = fields.next();
			const bytes base = fields.any();
			if (!fields.ok() || !fields.empty() || kind == MINIMUM || kind == MAXIMUM) {
				sound = false;
				return result;
			}
			if (kind != form)
				continue;
			result._any = true;
			if (form == ADDRESS)
				result._has = result._has || is_within(name, base);
			if (form != HOST)
				continue;
			result._has = result._has || is_under(name, base);
			if (excluding && name.size() > 2U && name[0U] == '*' && name[1U] == '.') {
				const bytes bare = !base.empty() && base[0U] == '.' ? base.without_prefix(1U) : base;
				result._has = result._has || (bare.size() > name.size() - 2U && is_under(bare, name.without_prefix(2U)));
			}
		}
		sound = sound && all.ok();
		return result;
	}

} // namespace


[[nodiscard]] auto ca::tls::impl::certificate::read(const ca::span<const ca::byte> der, self& out) noexcept -> bool {

	       out = self{};
	out._whole = der;
	reader outer{der};
	reader parts{outer.element(ca::tls::impl::DER_SEQUENCE)};
	out._signed = parts.whole(ca::tls::impl::DER_SEQUENCE);
	const bytes how = parts.element(ca::tls::impl::DER_SEQUENCE);
	out._signature = whole_bits(parts);
	if (!outer.ok() || !outer.empty() || !parts.ok() || !parts.empty() || out._signature.empty())
		return false;
	reader inner{out._signed};
	reader fields{inner.element(ca::tls::impl::DER_SEQUENCE)};
	ca::byte version = 0U;
	if (fields.next() == DER_FIRST) {
		reader number{fields.element(DER_FIRST)};
		const bytes digits = number.element(ca::tls::impl::DER_INTEGER);
		if (!number.ok() || !number.empty() || digits.size() != 1U || digits[0U] > 2U)
			return false;
		version = digits[0U];
	}
	(void)fields.element(ca::tls::impl::DER_INTEGER);
	const bytes again = fields.element(ca::tls::impl::DER_SEQUENCE);
	out._issuer = fields.whole(ca::tls::impl::DER_SEQUENCE);
	reader validity{fields.element(ca::tls::impl::DER_SEQUENCE)};
	out._subject = fields.whole(ca::tls::impl::DER_SEQUENCE);
	const bytes key = fields.element(ca::tls::impl::DER_SEQUENCE);
	if (!fields.ok() || !same(how, again) || !read_time(validity, out._not_before) || !read_time(validity, out._not_after) || !validity.empty() || !read_key(key, out))
		return false;
	out._signature_kind = signature_of(how);
	(void)fields.maybe(UNIQUE_ISSUER);
	(void)fields.maybe(UNIQUE_SUBJECT);
	if (fields.next() == DER_FOURTH) {
		out._has_extensions = true;
		if (version != 2U || !read_extensions(fields.element(DER_FOURTH), out))
			return false;
	}
	return fields.ok() && fields.empty();
}

[[nodiscard]] auto ca::tls::impl::certificate::is_signed_by(const self& issuer) const noexcept -> bool {

	 using how = ca::tls::impl::signature_kind;
	using kind = ca::tls::impl::key_kind;
	ca::byte digest[64];
	ca::usz size = 0U;
	ca::tls::impl::rsa_hash hash = ca::tls::impl::rsa_hash::sha256;
	switch (_signature_kind) {
	case how::ecdsa_sha256:
	case how::rsa_sha256: {
		ca::tls::impl::sha256 state;
		state.begin();
		state.add(_signed);
		state.end(ca::span<ca::byte>{digest, 32U});
		size = 32U;
		break;
	}
	case how::ecdsa_sha384:
	case how::rsa_sha384:
	case how::ecdsa_sha512:
	case how::rsa_sha512: {
		const bool narrow = _signature_kind == how::ecdsa_sha384 || _signature_kind == how::rsa_sha384;
		ca::tls::impl::sha512 state;
		if (narrow)
			state.begin_384();
		else
			state.begin();
		state.add(_signed);
		size = narrow ? 48U : 64U;
		state.end(ca::span<ca::byte>{digest, size});
		hash = narrow ? ca::tls::impl::rsa_hash::sha384 : ca::tls::impl::rsa_hash::sha512;
		break;
	}
	case how::ed25519:
		return issuer._key_kind == kind::ed25519 && ca::tls::impl::ed25519_verify(issuer._key, _signed, _signature);
	default:
		return false;
	}
	const bytes hashed{digest, size};
	if (_signature_kind == how::ecdsa_sha256 || _signature_kind == how::ecdsa_sha384 || _signature_kind == how::ecdsa_sha512) {
		if (issuer._key_kind == kind::p256)
			return ca::tls::impl::ecdsa_p256_verify_digest(issuer._key, hashed, _signature);
		return issuer._key_kind == kind::p384 && ca::tls::impl::ecdsa_p384_verify_digest(issuer._key, hashed, _signature);
	}
	ca::tls::impl::rsa_public key;
	return issuer._key_kind == kind::rsa && key.begin(issuer._key, issuer._exponent) && key.verify_pkcs1(hash, _signed, _signature);
}

[[nodiscard]] auto ca::tls::impl::certificate::is_for(const ca::sv::str name) const noexcept -> bool {

	ca::byte address[16];
	const ca::usz size = ca::tls::impl::read_address(name, address);
	const bytes wanted = text_of(name);
	ca::usz dot = 0U;
	while (dot < wanted.size() && wanted[dot] != '.')
		++dot;
	reader all{_names};
	while (all.ok() && !all.empty()) {
		const ca::byte form = all.next();
		const bytes entry = all.any();
		if (form == ADDRESS && size != 0U && same(entry, bytes{address, size}))
			return true;
		if (form != HOST || size != 0U)
			continue;
		if (same_text(entry, wanted))
			return true;
		if (entry.size() < 3U || entry[0U] != '*' || entry[1U] != '.' || dot == 0U || dot == wanted.size())
			continue;
		const bytes rest = entry.without_prefix(1U);
		bool has_dot = false;
		for (ca::usz i = 1U; i < rest.size(); ++i)
			has_dot = has_dot || rest[i] == '.';
		if (has_dot && same_text(rest, wanted.without_prefix(dot)))
			return true;
	}
	return false;
}

[[nodiscard]] auto ca::tls::impl::certificate::allows(const self& below) const noexcept -> bool {

	if (_permitted.empty() && _excluded.empty())
		return true;
	bool sound = true;
	reader all{below._names};
	(void)find(_permitted, HOST, {}, false, sound);
	(void)find(_excluded, HOST, {}, true, sound);
	while (sound && all.ok() && !all.empty()) {
		const ca::byte form = all.next();
		const bytes entry = all.any();
		const found permitted = find(_permitted, form, entry, false, sound);
		const found excluded = find(_excluded, form, entry, true, sound);
		if (form != HOST && form != ADDRESS) {
			if (permitted._any || excluded._any)
				return false;
			continue;
		}
		if (form == HOST && (entry.empty() || entry[0U] == '.'))
			return false;
		if ((permitted._any && !permitted._has) || excluded._has)
			return false;
	}
	return sound && all.ok();
}

[[nodiscard]] auto ca::tls::impl::certificate::has_usable_key(void) const noexcept -> bool {

	ca::tls::impl::rsa_public key;
	return _key_kind != ca::tls::impl::key_kind::unknown && (_key_kind != ca::tls::impl::key_kind::rsa || key.begin(_key, _exponent));
}

[[nodiscard]] auto ca::tls::impl::certificate::is_self_issued(void) const noexcept -> bool {
	return same(_subject, _issuer);
}

[[nodiscard]] auto ca::tls::impl::read_address(const ca::sv::str text, const ca::span<ca::byte> out) noexcept -> ca::usz {

	bool colons = false;
	for (const char c : text)
		colons = colons || c == ':';
	if (!colons) {
		ca::usz part = 0U;
		ca::usz digits = 0U;
		ca::u32 value = 0U;
		for (const char c : text) {
			if (c == '.') {
				if (digits == 0U || part == 3U)
					return 0U;
				out[part++] = static_cast<ca::byte>(value);
				     digits = 0U;
				      value = 0U;
				continue;
			}
			if (c < '0' || c > '9' || digits == 3U || (digits != 0U && value == 0U))
				return 0U;
			value = value * 10U + static_cast<ca::u32>(c - '0');
			++digits;
			if (value > 255U)
				return 0U;
		}
		if (part != 3U || digits == 0U)
			return 0U;
		out[3U] = static_cast<ca::byte>(value);
		return 4U;
	}
	ca::u16 groups[8] = {};
	ca::usz count = 0U;
	constexpr ca::usz none = 9U;
	ca::usz gap = none;
	ca::usz at = 0U;
	if (text.size() >= 2U && text[0U] == ':' && text[1U] == ':') {
		gap = 0U;
		 at = 2U;
	}
	while (at < text.size()) {
		ca::u32 value = 0U;
		ca::usz digits = 0U;
		for (; at < text.size() && text[at] != ':'; ++at, ++digits) {
			const char c = text[at];
			const bool letter = (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
			if (digits == 4U || (!letter && (c < '0' || c > '9')))
				return 0U;
			value = value << 4U | static_cast<ca::u32>(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
		}
		if (digits == 0U || count == 8U)
			return 0U;
		groups[count++] = static_cast<ca::u16>(value);
		if (at == text.size())
			break;
		++at;
		if (at < text.size() && text[at] == ':') {
			if (gap != none)
				return 0U;
			gap = count;
			++at;
		}
		else if (at == text.size())
			return 0U;
	}
	if (gap == none ? count != 8U : count == 8U)
		return 0U;
	const ca::usz missing = 8U - count;
	for (ca::usz i = 0U; i < 8U; ++i) {
		const ca::u16 group = i < gap ? groups[i] : (i < gap + missing ? ca::u16{0U} : groups[i - missing]);
		     out[2U * i] = static_cast<ca::byte>(group >> 8U);
		out[2U * i + 1U] = static_cast<ca::byte>(group);
	}
	return 16U;
}
