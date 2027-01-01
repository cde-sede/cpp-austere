#ifndef ca_collections_tls_impl_field25519_hpp
#define ca_collections_tls_impl_field25519_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u128.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/opaque.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- FIELD25519 ---------------------------------------------------------

	/* @DOC An integer modulo 2^255 - 19, the field of X25519 and Ed25519, in five limbs of 51
	   bits, least first, and its arithmetic. Limbs run a little over: every function takes and
	   leaves them under 2^51 + 2^13, so a value has several forms until store writes the one under
	   the modulus. No function branches on a value: times are fixed. Outputs may be the inputs. */
	struct field25519 final {
			using self = ca::tls::impl::field25519;

			static constexpr ca::u64 MASK = (ca::u64{1U} << 51U) - 1U;

			ca::u64 _limbs[5];

			/* @DOC The low 255 bits of 32 little-endian bytes. */
			static constexpr auto load(self& out, const ca::byte* const bytes) noexcept -> void {

				const auto word = [bytes](const ca::usz at) constexpr noexcept -> ca::u64 {
					ca::u64 value = 0U;
					for (ca::usz i = 0U; i < 8U; ++i)
						value |= static_cast<ca::u64>(bytes[at + i]) << (8U * i);
					return value;
				};
				out._limbs[0] = word(0U) & MASK;
				out._limbs[1] = (word(6U) >> 3U) & MASK;
				out._limbs[2] = (word(12U) >> 6U) & MASK;
				out._limbs[3] = (word(19U) >> 1U) & MASK;
				out._limbs[4] = (word(24U) >> 12U) & MASK;
			}

			/* @DOC The 32 little-endian bytes of the one integer under 2^255 - 19 that a stands for. */
			static constexpr auto store(ca::byte* const bytes, const self& a) noexcept -> void {

				ca::u64 h[5] = {};
				ca::u64 over = 0U;
				for (ca::usz i = 0U; i < 5U; ++i) {
					h[i] = a._limbs[i] + over;
					over = h[i] >> 51U;
					h[i] &= MASK;
				}
				h[0] += over * 19U;
				ca::u64 quotient = (h[0] + 19U) >> 51U;
				for (ca::usz i = 1U; i < 5U; ++i)
					quotient = (h[i] + quotient) >> 51U;
				over = quotient * 19U;
				for (ca::usz i = 0U; i < 5U; ++i) {
					h[i] += over;
					over = h[i] >> 51U;
					h[i] &= MASK;
				}
				const ca::u64 words[4] = {
					h[0] | h[1] << 51U,
					h[1] >> 13U | h[2] << 38U,
					h[2] >> 26U | h[3] << 25U,
					h[3] >> 39U | h[4] << 12U,
				};
				for (ca::usz i = 0U; i < 4U; ++i)
					for (ca::usz j = 0U; j < 8U; ++j)
						bytes[8U * i + j] = static_cast<ca::byte>(words[i] >> (8U * j));
			}

			/* @DOC Carries five wide limbs into five under 2^51 + 2^13; what leaves the top comes back
			   as 19 times itself. */
			static constexpr auto carry(self& out, ca::u128 r0, ca::u128 r1, ca::u128 r2, ca::u128 r3, ca::u128 r4) noexcept -> void {

				r1 += static_cast<ca::u64>(r0 >> 51U);
				r2 += static_cast<ca::u64>(r1 >> 51U);
				r3 += static_cast<ca::u64>(r2 >> 51U);
				r4 += static_cast<ca::u64>(r3 >> 51U);
				const ca::u64 low = (static_cast<ca::u64>(r0) & MASK) + static_cast<ca::u64>(r4 >> 51U) * 19U;
				out._limbs[0] = low & MASK;
				out._limbs[1] = (static_cast<ca::u64>(r1) & MASK) + (low >> 51U);
				out._limbs[2] = static_cast<ca::u64>(r2) & MASK;
				out._limbs[3] = static_cast<ca::u64>(r3) & MASK;
				out._limbs[4] = static_cast<ca::u64>(r4) & MASK;
			}

			/* @DOC a + b; a - b, twice the modulus added first so that no limb goes under zero. */
			static constexpr auto add(self& out, const self& a, const self& b) noexcept -> void {
				self::carry(out, a._limbs[0] + b._limbs[0], a._limbs[1] + b._limbs[1], a._limbs[2] + b._limbs[2], a._limbs[3] + b._limbs[3], a._limbs[4] + b._limbs[4]);
			}

			static constexpr auto subtract(self& out, const self& a, const self& b) noexcept -> void {
				self::carry(out, a._limbs[0] + 0xfffffffffffdaU - b._limbs[0], a._limbs[1] + 0xffffffffffffeU - b._limbs[1], a._limbs[2] + 0xffffffffffffeU - b._limbs[2],
					a._limbs[3] + 0xffffffffffffeU - b._limbs[3], a._limbs[4] + 0xffffffffffffeU - b._limbs[4]);
			}

			/* @DOC a b; a times a small factor, under 2^32. */
			static constexpr auto multiply(self& out, const self& a, const self& b) noexcept -> void {

				using wide = ca::u128;
				const ca::u64 a0 = a._limbs[0];
				const ca::u64 a1 = a._limbs[1];
				const ca::u64 a2 = a._limbs[2];
				const ca::u64 a3 = a._limbs[3];
				const ca::u64 a4 = a._limbs[4];
				const ca::u64 b0 = b._limbs[0];
				const ca::u64 b1 = b._limbs[1];
				const ca::u64 b2 = b._limbs[2];
				const ca::u64 b3 = b._limbs[3];
				const ca::u64 b4 = b._limbs[4];
				const ca::u64 c1 = b1 * 19U;
				const ca::u64 c2 = b2 * 19U;
				const ca::u64 c3 = b3 * 19U;
				const ca::u64 c4 = b4 * 19U;
				const wide r0 = static_cast<wide>(a0) * b0 + static_cast<wide>(a1) * c4 + static_cast<wide>(a2) * c3 + static_cast<wide>(a3) * c2 + static_cast<wide>(a4) * c1;
				const wide r1 = static_cast<wide>(a0) * b1 + static_cast<wide>(a1) * b0 + static_cast<wide>(a2) * c4 + static_cast<wide>(a3) * c3 + static_cast<wide>(a4) * c2;
				const wide r2 = static_cast<wide>(a0) * b2 + static_cast<wide>(a1) * b1 + static_cast<wide>(a2) * b0 + static_cast<wide>(a3) * c4 + static_cast<wide>(a4) * c3;
				const wide r3 = static_cast<wide>(a0) * b3 + static_cast<wide>(a1) * b2 + static_cast<wide>(a2) * b1 + static_cast<wide>(a3) * b0 + static_cast<wide>(a4) * c4;
				const wide r4 = static_cast<wide>(a0) * b4 + static_cast<wide>(a1) * b3 + static_cast<wide>(a2) * b2 + static_cast<wide>(a3) * b1 + static_cast<wide>(a4) * b0;
				self::carry(out, r0, r1, r2, r3, r4);
			}

			static constexpr auto multiply_small(self& out, const self& a, const ca::u64 factor) noexcept -> void {

				using wide = ca::u128;
				self::carry(out, static_cast<wide>(a._limbs[0]) * factor, static_cast<wide>(a._limbs[1]) * factor, static_cast<wide>(a._limbs[2]) * factor,
					static_cast<wide>(a._limbs[3]) * factor, static_cast<wide>(a._limbs[4]) * factor);
			}

			/* @DOC a squared count times over, count 1 or more. */
			static constexpr auto square(self& out, const self& a, const int count) noexcept -> void {

				self::multiply(out, a, a);
				for (int i = 1; i < count; ++i)
					self::multiply(out, out, out);
			}

			/* @DOC a to the powers 2^250 - 1 and 11, from which the two below are made. */
			static constexpr auto run(self& run250, self& a11, const self& a) noexcept -> void {

				self a2{};
				self a9{};
				self run5{};
				self run10{};
				self run20{};
				self run50{};
				self run100{};
				self t{};
				self::square(a2, a, 1);
				self::square(t, a2, 2);
				self::multiply(a9, t, a);
				self::multiply(a11, a9, a2);
				self::square(t, a11, 1);
				self::multiply(run5, t, a9);
				self::square(t, run5, 5);
				self::multiply(run10, t, run5);
				self::square(t, run10, 10);
				self::multiply(run20, t, run10);
				self::square(t, run20, 20);
				self::multiply(t, t, run20);
				self::square(t, t, 10);
				self::multiply(run50, t, run10);
				self::square(t, run50, 50);
				self::multiply(run100, t, run50);
				self::square(t, run100, 100);
				self::multiply(t, t, run100);
				self::square(t, t, 50);
				self::multiply(run250, t, run50);
			}

			/* @DOC a to the power 2^255 - 21: its inverse, or zero for zero. */
			static constexpr auto invert(self& out, const self& a) noexcept -> void {

				self run250{};
				self a11{};
				self::run(run250, a11, a);
				self::square(run250, run250, 5);
				self::multiply(out, run250, a11);
			}

			/* @DOC a to the power 2^252 - 3, (p - 5) / 8: what square roots are made of. */
			static constexpr auto power_252_3(self& out, const self& a) noexcept -> void {

				self run250{};
				self a11{};
				const self base = a;
				self::run(run250, a11, base);
				self::square(run250, run250, 2);
				self::multiply(out, run250, base);
			}

			/* @DOC Exchanges a and b when bit is 1, and does as much when it is 0. */
			static constexpr auto swap_if(const ca::u64 bit, self& a, self& b) noexcept -> void {

				const ca::u64 all = ca::opaque(0U - bit);
				for (ca::usz i = 0U; i < 5U; ++i) {
					const ca::u64 both = all & (a._limbs[i] ^ b._limbs[i]);
					a._limbs[i] ^= both;
					b._limbs[i] ^= both;
				}
			}

	}; // struct field25519

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_field25519_hpp
