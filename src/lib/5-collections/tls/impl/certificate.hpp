#ifndef ca_collections_tls_impl_certificate_hpp
#define ca_collections_tls_impl_certificate_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- CERTIFICATE --------------------------------------------------------

	/* @DOC The kinds of public keys ca verifies with; unknown for the others, which a certificate
	   may have and nothing is verified with. */
	enum class key_kind : ca::byte {
		unknown,
		p256,
		p384,
		ed25519,
		rsa,
	};

	/* @DOC How a certificate is signed: ECDSA, RSASSA-PKCS1-v1_5 or Ed25519; unknown for the
	   others, SHA-1's among them, which are never found good. */
	enum class signature_kind : ca::byte {
		unknown,
		ecdsa_sha256,
		ecdsa_sha384,
		ecdsa_sha512,
		rsa_sha256,
		rsa_sha384,
		rsa_sha512,
		ed25519,
	};

	/* @DOC An X.509 certificate (RFC 5280 4.1) taken apart: its fields are parts of the DER it was
	   read from, which must outlive it. What is read is what a path is judged by; the rest is
	   stepped over. */
	struct certificate final {
			using self = ca::tls::impl::certificate;

			static constexpr ca::u16 SIGNS = 0x80U;
			static constexpr ca::u16 SIGNS_CERTIFICATES = 0x04U;

			/* @DOC All of it; what is signed; the signature. */
			ca::span<const ca::byte> _whole;
			ca::span<const ca::byte> _signed;
			ca::span<const ca::byte> _signature;

			/* @DOC The names of who signed it and of whom it is for, as they are written. */
			ca::span<const ca::byte> _issuer;
			ca::span<const ca::byte> _subject;

			/* @DOC Its key: a point, 32 bytes, or a modulus and an exponent. */
			ca::span<const ca::byte> _key;
			ca::span<const ca::byte> _exponent;

			/* @DOC The names it is for besides its subject (subjectAltName), and those a
			   certificate under it may and may not have (nameConstraints): the contents of each
			   list. */
			ca::span<const ca::byte> _names;
			ca::span<const ca::byte> _permitted;
			ca::span<const ca::byte> _excluded;

			/* @DOC When it is valid, in seconds since 1970. */
			ca::i64 _not_before;
			ca::i64 _not_after;

			/* @DOC How many authorities may come under it, when _has_path_limit. */
			ca::u32 _path_limit;

			/* @DOC The first byte of its keyUsage, when _has_usage. */
			ca::u16 _usage;

			ca::tls::impl::key_kind _key_kind;
			ca::tls::impl::signature_kind _signature_kind;

			/* @DOC Whether its key is one a signature of TLS can be verified with: of a kind known
			   here, and for RSA of 2048 to 4096 bits. */
			[[nodiscard]] auto has_usable_key(void) const noexcept -> bool;

			/* @DOC Whether it has basicConstraints, and says there it is an authority; a keyUsage; an
			   extKeyUsage, and has serverAuth there; an extension marked critical that is not
			   known here; extensions at all (version 3). */
			bool _has_constraints;
			bool _is_authority;
			bool _has_path_limit;
			bool _has_usage;
			bool _has_purposes;
			bool _serves;
			bool _has_unknown_critical;
			bool _has_extensions;

			/* @DOC Reads a certificate; false for what is not one, whole and no more. */
			[[nodiscard]] static auto read(ca::span<const ca::byte> der, self& out) noexcept -> bool;

			/* @DOC Whether issuer's key signed this one. False as well for a signature or a key of a
			   kind unknown here, and when the two do not go together. */
			[[nodiscard]] auto is_signed_by(const self& issuer) const noexcept -> bool;

			/* @DOC Whether it is for name, a host name or an address as ca::tls::impl::is_server_name
			   has them, by its subjectAltName alone (RFC 9525): a name without regard to case, a
			   "*." entry for any one first label of a name that has two more, an address by its
			   bytes. */
			[[nodiscard]] auto is_for(ca::sv::str name) const noexcept -> bool;

			/* @DOC Whether the names of below's subjectAltName, a certificate under this one, are
			   within what this one's nameConstraints allow (RFC 5280 4.2.1.10): host names and
			   addresses, the forms a server is named by. A "*." name is excluded by a constraint
			   on any name it stands for. False as well for a name of another form when this one
			   constrains that form at all, for a host name that is empty or begins with a dot,
			   and for a constraint with a minimum or a maximum. Subjects are not looked at. */
			[[nodiscard]] auto allows(const self& below) const noexcept -> bool;

			/* @DOC Whether subject and issuer are the same: it signed itself, or its authority has
			   its name. */
			[[nodiscard]] auto is_self_issued(void) const noexcept -> bool;

	}; // struct certificate

	/* @DOC The 4 or 16 bytes of an address written as text, IPv4 with dots or IPv6 with colons;
	   0 when it is not one. */
	[[nodiscard]] auto read_address(ca::sv::str text, ca::span<ca::byte> out) noexcept -> ca::usz;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_certificate_hpp
