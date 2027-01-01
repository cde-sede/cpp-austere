#ifndef ca_collections_tls_impl_rsa_hpp
#define ca_collections_tls_impl_rsa_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/tls/impl/wide_modulus.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- RSA ----------------------------------------------------------------

	/* @DOC The hash of an RSA signature. */
	enum class rsa_hash : ca::byte {
		sha256,
		sha384,
		sha512,
	};

	/* @DOC The most an RSA signature takes, and the salt of those made here. */
	inline constexpr ca::usz RSA_MAX = 512U;
	inline constexpr ca::usz RSA_SALT = 32U;

	/* @DOC The public half of an RSA key (RFC 8017), and what it verifies: RSASSA-PSS as TLS 1.3
	   has it for handshakes (SHA-256, MGF1 with SHA-256, a salt of 32 bytes), and RSASSA-PKCS1-v1_5
	   as certificates are signed. */
	class rsa_public final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::rsa_public;


			// -- private members --------------------------------------------

			ca::tls::impl::wide_modulus _modulus;
			ca::u64 _exponent;


		public:

			// -- accessors --------------------------------------------------

			/* @DOC How many bytes a signature is: the modulus's. */
			[[nodiscard]] auto size(void) const noexcept -> ca::usz {
				return (_modulus.bits() + 7U) / 8U;
			}

			[[nodiscard]] auto modulus(void) const noexcept -> const ca::tls::impl::wide_modulus& {
				return _modulus;
			}

			[[nodiscard]] auto exponent(void) const noexcept -> ca::u64 {
				return _exponent;
			}


			// -- methods ----------------------------------------------------

			/* @DOC Takes a modulus and an exponent, big-endian without a zero byte first, as a DER
			   INTEGER has them. False for a modulus under 2048 bits, over 4096 or even, and for an
			   exponent that is even, under 3 or over 64 bits. */
			[[nodiscard]] auto begin(ca::span<const ca::byte> modulus, ca::span<const ca::byte> exponent) noexcept -> bool;

			/* @DOC Whether signature is content's. */
			[[nodiscard]] auto verify_pss(ca::span<const ca::byte> content, ca::span<const ca::byte> signature) const noexcept -> bool;

			[[nodiscard]] auto verify_pkcs1(ca::tls::impl::rsa_hash hash, ca::span<const ca::byte> content, ca::span<const ca::byte> signature) const noexcept -> bool;

			/* @DOC The size() bytes of signature to the power of the exponent; false when they are
			   not size() or not under the modulus. */
			[[nodiscard]] auto apply(ca::span<const ca::byte> signature, ca::span<ca::byte> out) const noexcept -> bool;

	}; // class rsa_public


	/* @DOC An RSA key, and what it signs: RSASSA-PSS as rsa_public verifies it. The power is taken
	   modulo each prime and the two put together (RFC 8017 5.1.2, 2 b), then checked with the
	   public half before it leaves, so that a fault gives nothing away. The time of sign_pss
	   depends on the sizes of the primes only. */
	class rsa_private final {


		private:

			// -- private types ----------------------------------------------

			  using self = ca::tls::impl::rsa_private;
			using number = ca::tls::impl::wide_number;


			// -- private members --------------------------------------------

			ca::tls::impl::rsa_public _public;
			ca::tls::impl::wide_modulus _first;
			ca::tls::impl::wide_modulus _second;
			number _first_exponent;
			number _second_exponent;
			number _coefficient;


		public:

			// -- accessors --------------------------------------------------

			[[nodiscard]] auto size(void) const noexcept -> ca::usz {
				return _public.size();
			}

			[[nodiscard]] auto half(void) const noexcept -> const ca::tls::impl::rsa_public& {
				return _public;
			}


			// -- methods ----------------------------------------------------

			/* @DOC Takes the fields of an RSAPrivateKey (RFC 8017 A.1.2) but the private exponent:
			   modulus, public exponent, the two primes, the exponent of each and the coefficient,
			   big-endian without a zero byte first. False for what rsa_public refuses, for primes
			   that are not half of the modulus each, and for fields that do not go together: one
			   power is taken and checked. */
			[[nodiscard]] auto begin(ca::span<const ca::byte> modulus, ca::span<const ca::byte> exponent, ca::span<const ca::byte> first, ca::span<const ca::byte> second,
				ca::span<const ca::byte> first_exponent, ca::span<const ca::byte> second_exponent, ca::span<const ca::byte> coefficient) noexcept -> bool;

			/* @DOC Forgets the key. */
			auto end(void) noexcept -> void;

			/* @DOC Signs content with a salt of RSA_SALT random bytes into the size() bytes of
			   signature. False when the check of the result fails, which a sound key and machine
			   do not see. */
			[[nodiscard]] auto sign_pss(ca::span<const ca::byte> content, ca::span<const ca::byte> salt, ca::span<ca::byte> signature) const noexcept -> bool;


		private:

			// -- private methods --------------------------------------------

			/* The plain number under the modulus to the power of the private exponent; false when
			   the public exponent does not give it back. */
			[[nodiscard]] auto _power(number& out, const number& a) const noexcept -> bool;

	}; // class rsa_private

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_rsa_hpp
