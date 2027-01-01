#ifndef ca_collections_tls_impl_wide_modulus_hpp
#define ca_collections_tls_impl_wide_modulus_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- WIDE NUMBER --------------------------------------------------------

	/* @DOC An integer of up to 4096 bits in 64-bit limbs, least first; those past the size of the
	   modulus it is used under are zero. */
	struct wide_number final {
			using self = ca::tls::impl::wide_number;

			static constexpr ca::usz LIMBS = 64U;

			ca::u64 _limbs[LIMBS];
	}; // struct wide_number


	// -- WIDE MODULUS -------------------------------------------------------

	/* @DOC Arithmetic modulo an odd number whose size is known when it runs, of 2 to 64 limbs: the
	   moduli of RSA and their primes. As ca::tls::impl::modulus, operands and results are under
	   the modulus, products are Montgomery's, and outputs may be the inputs. The modulus may be a
	   secret itself: the time of every function depends on the number of its limbs and on nothing
	   else of it or of the operands, but power_public's, which depends on its exponent. */
	class wide_modulus final {


		private:

			// -- private types ----------------------------------------------

			  using self = ca::tls::impl::wide_modulus;
			using number = ca::tls::impl::wide_number;


			// -- private members --------------------------------------------

			number _value;
			number _one;
			number _square;
			ca::u64 _negative_inverse;
			ca::usz _size;


		public:

			// -- accessors --------------------------------------------------

			/* @DOC How many limbs, and how many bits, the modulus has. */
			[[nodiscard]] auto size(void) const noexcept -> ca::usz {
				return _size;
			}

			[[nodiscard]] auto bits(void) const noexcept -> ca::usz;

			[[nodiscard]] auto value(void) const noexcept -> const number& {
				return _value;
			}

			/* @DOC 1 in Montgomery form. */
			[[nodiscard]] auto one(void) const noexcept -> const number& {
				return _one;
			}


			// -- methods ----------------------------------------------------

			/* @DOC Takes the modulus that big-endian bytes spell, without a zero byte first. False
			   when it is even, under 2 limbs or over 64. */
			[[nodiscard]] auto begin(ca::span<const ca::byte> bytes) noexcept -> bool;

			/* @DOC Forgets the modulus. */
			auto end(void) noexcept -> void;

			/* @DOC a + b, a - b; in either form, the same for all three. */
			auto add(number& out, const number& a, const number& b) const noexcept -> void;

			auto subtract(number& out, const number& a, const number& b) const noexcept -> void;

			/* @DOC a b / 2^(64 size()): the product of two Montgomery forms in that form, a Montgomery
			   form times a plain number as a plain number. */
			auto multiply(number& out, const number& a, const number& b) const noexcept -> void;

			/* @DOC A plain number into Montgomery form, and back. */
			auto enter(number& out, const number& a) const noexcept -> void;

			auto leave(number& out, const number& a) const noexcept -> void;

			/* @DOC a, in Montgomery form, to the power exponent, a secret of as many limbs as the
			   modulus: four squares and one product per four bits, the product's operand read from
			   all sixteen it can be. */
			auto power(number& out, const number& a, const number& exponent) const noexcept -> void;

			/* @DOC a, in Montgomery form, to the power exponent, which is public and not zero. */
			auto power_public(number& out, const number& a, ca::u64 exponent) const noexcept -> void;

			/* @DOC The plain number that big-endian bytes spell; false, in the same time, when it is
			   not under the modulus. bytes are no more than 8 size(). */
			[[nodiscard]] auto read(number& out, ca::span<const ca::byte> bytes) const noexcept -> bool;

			/* @DOC The plain number of count limbs at limbs, of any size, modulo the modulus. */
			auto reduce(number& out, const ca::u64* limbs, ca::usz count) const noexcept -> void;

			/* @DOC The big-endian bytes of a plain number, as many as bytes has: zeros first when
			   that is more than the number needs, its low bytes when it is less. */
			static auto write(ca::span<ca::byte> bytes, const number& a) noexcept -> void;

			/* @DOC The limbs of the number big-endian bytes spell, of 512 at most. */
			static auto load(number& out, ca::span<const ca::byte> bytes) noexcept -> void;

	}; // class wide_modulus

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_wide_modulus_hpp
