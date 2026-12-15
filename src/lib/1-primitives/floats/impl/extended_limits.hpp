#ifndef ca_primitives_floats_impl_extended_limits_hpp
#define ca_primitives_floats_impl_extended_limits_hpp

#include "1-primitives/bit/endian.hpp"
#include "1-primitives/config/architecture.hpp"
#include "1-primitives/floats/f128.hpp"
#include "1-primitives/floats/f16.hpp"
#include "1-primitives/integers/u64.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- EXTENDED LIMITS ----------------------------------------------------

	namespace impl {

		/* @DOC The constants of ca::limits for ca::f16 and ca::f128, one specialization each.
		   binary128's come from bit patterns: clang defines no __FLT128_* macros. */
		template <typename T>
		struct extended_limits;

#if ca_target_feature(f16)

		template <>
		struct extended_limits<ca::f16> final {


			private:

				// -- private types ------------------------------------------

				using self = ca::impl::extended_limits<ca::f16>;


			public:

				// -- accessors ----------------------------------------------

				static consteval auto min(void) noexcept -> ca::f16 {
					return __FLT16_MIN__;
				}

				static consteval auto max(void) noexcept -> ca::f16 {
					return __FLT16_MAX__;
				}

				static consteval auto epsilon(void) noexcept -> ca::f16 {
					return __FLT16_EPSILON__;
				}

				static consteval auto infinity(void) noexcept -> ca::f16 {
					return __builtin_inff16();
				}

				static consteval auto quiet_nan(void) noexcept -> ca::f16 {
					return __builtin_nanf16("");
				}

				static consteval auto signaling_nan(void) noexcept -> ca::f16 {
					return __builtin_nansf16("");
				}

		}; // struct extended_limits

#endif

#if ca_target_feature(f128)

		template <>
		struct extended_limits<ca::f128> final {


			private:

				// -- private types ------------------------------------------

				using self = ca::impl::extended_limits<ca::f128>;

				struct little final {
						using self = ca::impl::extended_limits<ca::f128>::little;
						ca::u64 _low;
						ca::u64 _high;
				}; // struct little

				struct big final {
						using self = ca::impl::extended_limits<ca::f128>::big;
						ca::u64 _high;
						ca::u64 _low;
				}; // struct big



			public:

				// -- accessors ----------------------------------------------

				static consteval auto min(void) noexcept -> ca::f128 {
					return self::_of(0x0001000000000000ULL, 0U);
				}

				static consteval auto max(void) noexcept -> ca::f128 {
					return self::_of(0x7FFEFFFFFFFFFFFFULL, ~0ULL);
				}

				static consteval auto epsilon(void) noexcept -> ca::f128 {
					return self::_of(0x3F8F000000000000ULL, 0U);
				}

				static consteval auto infinity(void) noexcept -> ca::f128 {
					return __builtin_inff128();
				}

				static consteval auto quiet_nan(void) noexcept -> ca::f128 {
					return __builtin_nanf128("");
				}

				static consteval auto signaling_nan(void) noexcept -> ca::f128 {
					return __builtin_nansf128("");
				}


			private:

				// -- private methods ----------------------------------------

				static consteval auto _of(const ca::u64 high, const ca::u64 low) noexcept -> ca::f128 {

					if constexpr (ca::endian::native == ca::endian::little)
						return __builtin_bit_cast(ca::f128, little{low, high});
					else
						return __builtin_bit_cast(ca::f128, big{high, low});
				}

		}; // struct extended_limits

#endif

	} // namespace impl

} // namespace ca

#endif // ca_primitives_floats_impl_extended_limits_hpp
