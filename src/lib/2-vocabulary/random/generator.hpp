#ifndef ca_vocabulary_random_generator_hpp
#define ca_vocabulary_random_generator_hpp

#include "1-primitives/bit/rotl.hpp"
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/is_integral.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "2-vocabulary/span.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	/* @DOC Pseudo-random numbers: a fast generator to seed, and what to draw from it. */
	namespace random {


		// -- GENERATOR ------------------------------------------------------

		/* @DOC A pseudo-random generator: 256 bits of state, a period of 2^256 - 1, a draw in a
		   few additions, shifts and rotations (xoshiro256++, Blackman and Vigna). The same seed
		   gives the same sequence in every run, on every machine: for simulations, tests,
		   shuffles, sampling. Not for secrets: a few outputs give the state away, so keys and
		   tokens come from ca::sys::getentropy. Seed it from a number, or from the system with
		   ca::random::seeded(). One generator serves one thread at a time; fork() makes one
		   for another thread. Trivially copyable: a copy continues the same sequence. */
		class generator final {


			private:

				// -- private types ------------------------------------------

				using self = ca::random::generator;


				// -- private members ----------------------------------------

				ca::u64 _state[4];


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC The sequence of seed: its 64 bits spread over the state by splitmix64, so
				   seeds as close as 1 and 2 give unrelated sequences. */
				constexpr explicit generator(ca::u64 seed) noexcept
				: _state{} {
					for (ca::u64& word : _state) {
						seed += 0x9E37'79B9'7F4A'7C15U;
						ca::u64 mixed = seed;
						mixed = (mixed ^ (mixed >> 30U)) * 0xBF58'476D'1CE4'E5B9U;
						mixed = (mixed ^ (mixed >> 27U)) * 0x94D0'49BB'1331'11EBU;
						 word = mixed ^ (mixed >> 31U);
					}
				}

				/* @DOC The generator in exactly this state, as state() gave it or as 256 bits of
				   entropy make it. All zero, the one state the sequence never leaves, is taken as
				   the seed 0. */
				[[nodiscard]] static constexpr auto from_state(const ca::u64 a, const ca::u64 b, const ca::u64 c, const ca::u64 d) noexcept -> self {

					self made{0U};
					if ((a | b | c | d) != 0U) {
						made._state[0] = a;
						made._state[1] = b;
						made._state[2] = c;
						made._state[3] = d;
					}
					return made;
				}


				// -- accessors ----------------------------------------------

				/* @DOC Word index (0 to 3) of the state, to save a generator and make it again with
				   from_state. Traps when index > 3. */
				[[nodiscard]] constexpr auto state(const ca::usz index) const noexcept -> ca::u64 {

					if (index > 3U) [[unlikely]]
						ca::trap("ca::random::generator: state index out of range");
					return _state[index];
				}


				// -- methods ------------------------------------------------

				/* @DOC The next 64 random bits. */
				[[nodiscard]] constexpr auto next(void) noexcept -> ca::u64 {

					const ca::u64 drawn = ca::rotl(_state[0] + _state[3], 23) + _state[0];
					const ca::u64 shifted = _state[1] << 17U;
					_state[2] ^= _state[0];
					_state[3] ^= _state[1];
					_state[1] ^= _state[2];
					_state[0] ^= _state[3];
					_state[2] ^= shifted;
					_state[3]  = ca::rotl(_state[3], 45);
					return drawn;
				}

				/* @DOC An integer in [0, bound), each as likely as the others: no modulo bias, one
				   multiplication and seldom a second draw (Lemire's method). Traps when bound is 0. */
				[[nodiscard]] constexpr auto below(const ca::u64 bound) noexcept -> ca::u64 {

					if (bound == 0U) [[unlikely]]
						ca::trap("ca::random::generator: below(0)");
					__extension__ using wide = unsigned __int128;
					wide product = static_cast<wide>(this->next()) * bound;
					if (static_cast<ca::u64>(product) < bound) [[unlikely]] {
						const ca::u64 threshold = (0U - bound) % bound;
						while (static_cast<ca::u64>(product) < threshold)
							product = static_cast<wide>(this->next()) * bound;
					}
					return static_cast<ca::u64>(product >> 64U);
				}

				/* @DOC An integer in [low, high], both ends included, each as likely as the others,
				   of the type of the ends: `between(1, 6)` rolls a die. Traps when high < low. */
				template <typename T>
				requires ca::is_integral<T> && (!ca::is_same<T, bool>) && (sizeof(T) <= sizeof(ca::u64))
				[[nodiscard]] constexpr auto between(const T low, const T high) noexcept -> T {

					if (high < low) [[unlikely]]
						ca::trap("ca::random::generator: between(low, high) with high < low");
					const ca::u64 width = static_cast<ca::u64>(high) - static_cast<ca::u64>(low);
					const ca::u64 offset = width == ~ca::u64{0U} ? this->next() : this->below(width + 1U);
					return static_cast<T>(static_cast<ca::u64>(low) + offset);
				}

				/* @DOC A float in [0, 1), every multiple of 2^-53 (2^-24 for f32) as likely as the
				   others; 1 is never drawn. */
				template <typename F = ca::f64>
				requires ca::is_same<F, ca::f64> || ca::is_same<F, ca::f32>
				[[nodiscard]] constexpr auto uniform(void) noexcept -> F {

					if constexpr (ca::is_same<F, ca::f64>)
						return static_cast<ca::f64>(this->next() >> 11U) * 0x1.0p-53;
					else
						return static_cast<ca::f32>(this->next() >> 40U) * 0x1.0p-24F;
				}

				/* @DOC A float in [low, high): low + (high - low) * uniform(), which rounding may
				   bring to high itself when the two are close. */
				template <typename F>
				requires ca::is_same<F, ca::f64> || ca::is_same<F, ca::f32>
				[[nodiscard]] constexpr auto uniform(const F low, const F high) noexcept -> F {
					return low + (high - low) * this->uniform<F>();
				}

				/* @DOC True with the given probability: never at 0 or below, always at 1 or above. */
				[[nodiscard]] constexpr auto chance(const ca::f64 probability) noexcept -> bool {
					return this->uniform<ca::f64>() < probability;
				}

				/* @DOC Fills buffer with random bytes, eight from each draw, low byte first: the same
				   bytes on every machine. */
				constexpr auto fill(const ca::span<ca::byte> buffer) noexcept -> void {

					ca::u64 drawn = 0U;
					for (ca::usz i = 0U; i < buffer.size(); ++i) {
						if (i % 8U == 0U)
							drawn = this->next();
						buffer[i] = static_cast<ca::byte>(drawn);
						  drawn >>= 8U;
					}
				}

				/* @DOC Moves the generator 2^128 draws ahead, in the time of a few hundred draws. */
				constexpr auto jump(void) noexcept -> void {

					constexpr ca::u64 polynomial[4] = {0x180E'C6D3'3CFD'0ABAU, 0xD5A6'1266'F0C9'392CU, 0xA958'2618'E03F'C9AAU, 0x39AB'DC45'29B1'661CU};
					ca::u64 jumped[4] = {0U, 0U, 0U, 0U};
					for (const ca::u64 word : polynomial) {
						for (ca::u64 bit = 1U; bit != 0U; bit <<= 1U) {
							if ((word & bit) != 0U) {
								for (ca::usz i = 0U; i < 4U; ++i)
									jumped[i] ^= _state[i];
							}
							static_cast<void>(this->next());
						}
					}
					for (ca::usz i = 0U; i < 4U; ++i)
						_state[i] = jumped[i];
				}

				/* @DOC A generator for another thread or another part of a computation: it continues
				   from here, and this one jumps 2^128 draws ahead, so the two never give the same
				   numbers. 2^128 forks, each good for 2^128 draws. */
				[[nodiscard]] constexpr auto fork(void) noexcept -> self {

					const self here = *this;
					this->jump();
					return here;
				}

		}; // class generator

	} // namespace random

} // namespace ca

#endif // ca_vocabulary_random_generator_hpp
