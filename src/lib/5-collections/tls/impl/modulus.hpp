#ifndef ca_collections_tls_impl_modulus_hpp
#define ca_collections_tls_impl_modulus_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u128.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/opaque.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- RESIDUE ------------------------------------------------------------

	/* @DOC An integer of N 64-bit limbs, least first: one under a modulus, as itself or in
	   Montgomery form (times 2^(64 N)), whichever the function it is given to says. */
	template <ca::usz N>
	struct residue final {
			using self = ca::tls::impl::residue<N>;

			ca::u64 _limbs[N];
	}; // struct residue


	// -- MODULUS ------------------------------------------------------------

	/* @DOC Arithmetic modulo an odd number of N limbs with its top bit set or not, prime where
	   invert is used: the fields and the orders of the curves. Operands are under the modulus, and
	   so are results. Nothing branches on a value or indexes by one: the time of every function
	   depends on N alone, but power's, which also depends on its exponent and is given public ones
	   only. Outputs may be the inputs. */
	template <ca::usz N>
	class modulus final {


		private:

			// -- private types ----------------------------------------------

			  using self = ca::tls::impl::modulus<N>;
			using number = ca::tls::impl::residue<N>;


			// -- private members --------------------------------------------

			number _value;
			number _one;
			number _square;
			ca::u64 _negative_inverse;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC The modulus value, odd. */
			explicit constexpr modulus(const number& value) noexcept
			: _value{value}, _one{}, _square{}, _negative_inverse{0U} {

				ca::u64 inverse = 1U;
				for (int i = 0; i < 6; ++i)
					inverse *= 2U - value._limbs[0] * inverse;
				_negative_inverse = 0U - inverse;
				number power{};
				power._limbs[0] = 1U;
				for (ca::usz i = 0U; i < 64U * N; ++i)
					this->add(power, power, power);
				_one = power;
				for (ca::usz i = 0U; i < 64U * N; ++i)
					this->add(power, power, power);
				_square = power;
			}


			// -- accessors --------------------------------------------------

			[[nodiscard]] constexpr auto value(void) const noexcept -> const number& {
				return _value;
			}

			/* @DOC 1 in Montgomery form. */
			[[nodiscard]] constexpr auto one(void) const noexcept -> const number& {
				return _one;
			}


			// -- methods ----------------------------------------------------

			/* @DOC a + b, a - b; in either form, the same for all three. */
			constexpr auto add(number& out, const number& a, const number& b) const noexcept -> void {

				number sum;
				ca::u64 carry = 0U;
				for (ca::usz i = 0U; i < N; ++i) {
					const ca::u128 wide = static_cast<ca::u128>(a._limbs[i]) + b._limbs[i] + carry;
					sum._limbs[i] = static_cast<ca::u64>(wide);
					        carry = static_cast<ca::u64>(wide >> 64U);
				}
				number less;
				const ca::u64 under = self::_subtract(less, sum, _value);
				self::_choose(out, less, sum, under & (carry - 1U));
			}

			constexpr auto subtract(number& out, const number& a, const number& b) const noexcept -> void {

				number difference;
				const ca::u64 under = ca::opaque(self::_subtract(difference, a, b));
				ca::u64 carry = 0U;
				for (ca::usz i = 0U; i < N; ++i) {
					const ca::u128 wide = static_cast<ca::u128>(difference._limbs[i]) + (_value._limbs[i] & under) + carry;
					out._limbs[i] = static_cast<ca::u64>(wide);
					        carry = static_cast<ca::u64>(wide >> 64U);
				}
			}

			/* @DOC a b / 2^(64 N): the product of two Montgomery forms in that form, a Montgomery form
			   times a plain number as a plain number. */
			constexpr auto multiply(number& out, const number& a, const number& b) const noexcept -> void {

				ca::u64 t[N + 2U] = {};
				for (ca::usz i = 0U; i < N; ++i) {
					ca::u64 carry = 0U;
					for (ca::usz j = 0U; j < N; ++j) {
						const ca::u128 wide = static_cast<ca::u128>(a._limbs[j]) * b._limbs[i] + t[j] + carry;
						 t[j] = static_cast<ca::u64>(wide);
						carry = static_cast<ca::u64>(wide >> 64U);
					}
					ca::u128 top = static_cast<ca::u128>(t[N]) + carry;
					     t[N] = static_cast<ca::u64>(top);
					t[N + 1U] = static_cast<ca::u64>(top >> 64U);
					const ca::u64 factor = t[0] * _negative_inverse;
					carry = static_cast<ca::u64>((static_cast<ca::u128>(factor) * _value._limbs[0] + t[0]) >> 64U);
					for (ca::usz j = 1U; j < N; ++j) {
						const ca::u128 wide = static_cast<ca::u128>(factor) * _value._limbs[j] + t[j] + carry;
						t[j - 1U] = static_cast<ca::u64>(wide);
						    carry = static_cast<ca::u64>(wide >> 64U);
					}
					      top = static_cast<ca::u128>(t[N]) + carry;
					t[N - 1U] = static_cast<ca::u64>(top);
					     t[N] = t[N + 1U] + static_cast<ca::u64>(top >> 64U);
				}
				number whole;
				for (ca::usz i = 0U; i < N; ++i)
					whole._limbs[i] = t[i];
				number less;
				const ca::u64 under = self::_subtract(less, whole, _value);
				self::_choose(out, less, whole, under & (t[N] - 1U));
			}

			/* @DOC A plain number into Montgomery form, and back. */
			constexpr auto enter(number& out, const number& a) const noexcept -> void {
				this->multiply(out, a, _square);
			}

			constexpr auto leave(number& out, const number& a) const noexcept -> void {

				number plain{};
				plain._limbs[0] = 1U;
				this->multiply(out, a, plain);
			}

			/* @DOC a, in Montgomery form, to the power exponent, a public number; and its inverse
			   modulo a prime, its power modulus - 2 (zero for zero). */
			constexpr auto power(number& out, const number& a, const number& exponent) const noexcept -> void {

				number result = _one;
				const number base = a;
				for (ca::usz i = 64U * N; i-- != 0U;) {
					this->multiply(result, result, result);
					if ((exponent._limbs[i / 64U] >> (i % 64U) & 1U) != 0U)
						this->multiply(result, result, base);
				}
				out = result;
			}

			constexpr auto invert(number& out, const number& a) const noexcept -> void {

				number exponent = _value;
				exponent._limbs[0] -= 2U;
				this->power(out, a, exponent);
			}

			/* @DOC The plain number that 8 N big-endian bytes spell; false, in the same time, when it
			   is not under the modulus. */
			[[nodiscard]] constexpr auto read(number& out, const ca::byte* const bytes) const noexcept -> bool {

				for (ca::usz i = 0U; i < N; ++i) {
					ca::u64 limb = 0U;
					for (ca::usz j = 0U; j < 8U; ++j)
						limb = limb << 8U | bytes[8U * (N - 1U - i) + j];
					out._limbs[i] = limb;
				}
				number less;
				return self::_subtract(less, out, _value) != 0U;
			}

			/* @DOC The plain number that size big-endian bytes spell, of any size, modulo the
			   modulus. */
			constexpr auto reduce(number& out, const ca::byte* const bytes, const ca::usz size) const noexcept -> void {

				number sum{};
				for (ca::usz i = 0U; i < size; ++i) {
					for (int doubling = 0; doubling < 8; ++doubling)
						this->add(sum, sum, sum);
					number digit{};
					digit._limbs[0] = bytes[i];
					number less;
					const ca::u64 under = self::_subtract(less, digit, _value);
					self::_choose(digit, less, digit, under);
					this->add(sum, sum, digit);
				}
				out = sum;
			}

			/* @DOC The 8 N big-endian bytes of a plain number. */
			static constexpr auto write(ca::byte* const bytes, const number& a) noexcept -> void {
				for (ca::usz i = 0U; i < N; ++i)
					for (ca::usz j = 0U; j < 8U; ++j)
						bytes[8U * (N - 1U - i) + j] = static_cast<ca::byte>(a._limbs[i] >> (56U - 8U * j));
			}

			/* @DOC All ones when a is zero, when a and b are the same; zero otherwise. */
			[[nodiscard]] static constexpr auto is_zero(const number& a) noexcept -> ca::u64 {

				ca::u64 any = 0U;
				for (ca::usz i = 0U; i < N; ++i)
					any |= a._limbs[i];
				return ((any | (0U - any)) >> 63U) - 1U;
			}

			[[nodiscard]] static constexpr auto same(const number& a, const number& b) noexcept -> ca::u64 {

				ca::u64 any = 0U;
				for (ca::usz i = 0U; i < N; ++i)
					any |= a._limbs[i] ^ b._limbs[i];
				return ((any | (0U - any)) >> 63U) - 1U;
			}

			/* @DOC b when mask is all ones, a when it is zero. */
			static constexpr auto choose(number& out, const number& a, const number& b, const ca::u64 mask) noexcept -> void {
				self::_choose(out, a, b, mask);
			}


		private:

			// -- private methods --------------------------------------------

			/* All ones when a is under b, else zero; out is a - b modulo 2^(64 N). */
			[[nodiscard]] static constexpr auto _subtract(number& out, const number& a, const number& b) noexcept -> ca::u64 {

				ca::u64 borrow = 0U;
				for (ca::usz i = 0U; i < N; ++i) {
					const ca::u128 difference = static_cast<ca::u128>(a._limbs[i]) - b._limbs[i] - borrow;
					out._limbs[i] = static_cast<ca::u64>(difference);
					       borrow = static_cast<ca::u64>(difference >> 64U) & 1U;
				}
				return 0U - borrow;
			}

			/* b when mask is all ones, a when it is zero. */
			static constexpr auto _choose(number& out, const number& a, const number& b, const ca::u64 mask) noexcept -> void {

				const ca::u64 all = ca::opaque(mask);
				for (ca::usz i = 0U; i < N; ++i)
					out._limbs[i] = (a._limbs[i] & ~all) | (b._limbs[i] & all);
			}

	}; // class modulus

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_modulus_hpp
