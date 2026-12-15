#ifndef ca_primitives_limits_hpp
#define ca_primitives_limits_hpp

#include "1-primitives/floats/impl/extended_limits.hpp"
#include "1-primitives/floats/impl/is_float_format.hpp"
#include "1-primitives/floats/impl/signaling_long_double.hpp"
#include "1-primitives/traits/is_integral.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/is_signed.hpp"
#include "1-primitives/traits/make_unsigned.hpp"
#include "1-primitives/traits/remove_cv.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LIMITS -------------------------------------------------------------

	/* @DOC Range of an arithmetic type: min, max, lowest. Floating points, ca::f16 and ca::f128
	   included, add epsilon, infinity, quiet_nan, signaling_nan; their min is the smallest
	   positive normal. Not instantiable. */
	template <typename T>
	struct limits final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::limits<T>;


		public:

			// -- public lifecycle -------------------------------------------

			limits(void) = delete;


			// -- accessors --------------------------------------------------

			static consteval auto min(void) noexcept -> T requires ca::is_integral<T> {

				if constexpr (ca::is_signed<T>)
					return static_cast<T>(-self::max() - 1);
				else
					return static_cast<T>(0U);
			}

			static consteval auto max(void) noexcept -> T requires ca::is_integral<T> {

				if constexpr (ca::is_same<ca::remove_cv<T>, bool>)
					return true;
				else if constexpr (ca::is_signed<T>)
					return static_cast<T>(static_cast<ca::make_unsigned<T>>(~static_cast<ca::make_unsigned<T>>(0U)) >> 1U);
				else
					return static_cast<T>(~static_cast<T>(0U));
			}

			static consteval auto lowest(void) noexcept -> T requires ca::is_integral<T> {
				return self::min();
			}

			/* @DOC Each floating-point accessor names long double only in its last branch, and
			   there only through T, so float and double stay usable where the target refuses
			   long double (x86-64 under -mgeneral-regs-only). */
			static consteval auto min(void) noexcept -> T requires ca::impl::is_float_format<T> {

				if constexpr (ca::impl::is_extended_float<T>)
					return ca::impl::extended_limits<ca::remove_cv<T>>::min();
				else if constexpr (self::_is<float>)
					return __FLT_MIN__;
				else if constexpr (self::_is<double>)
					return __DBL_MIN__;
				else
					return __LDBL_MIN__;
			}

			static consteval auto max(void) noexcept -> T requires ca::impl::is_float_format<T> {

				if constexpr (ca::impl::is_extended_float<T>)
					return ca::impl::extended_limits<ca::remove_cv<T>>::max();
				else if constexpr (self::_is<float>)
					return __FLT_MAX__;
				else if constexpr (self::_is<double>)
					return __DBL_MAX__;
				else
					return __LDBL_MAX__;
			}

			static consteval auto lowest(void) noexcept -> T requires ca::impl::is_float_format<T> {
				return -self::max();
			}

			static consteval auto epsilon(void) noexcept -> T requires ca::impl::is_float_format<T> {

				if constexpr (ca::impl::is_extended_float<T>)
					return ca::impl::extended_limits<ca::remove_cv<T>>::epsilon();
				else if constexpr (self::_is<float>)
					return __FLT_EPSILON__;
				else if constexpr (self::_is<double>)
					return __DBL_EPSILON__;
				else
					return __LDBL_EPSILON__;
			}

			static consteval auto infinity(void) noexcept -> T requires ca::impl::is_float_format<T> {

				if constexpr (ca::impl::is_extended_float<T>)
					return ca::impl::extended_limits<ca::remove_cv<T>>::infinity();
				else if constexpr (self::_is<float>)
					return __builtin_huge_valf();
				else
					return static_cast<T>(__builtin_huge_val());
			}

			static consteval auto quiet_nan(void) noexcept -> T requires ca::impl::is_float_format<T> {

				if constexpr (ca::impl::is_extended_float<T>)
					return ca::impl::extended_limits<ca::remove_cv<T>>::quiet_nan();
				else if constexpr (self::_is<float>)
					return __builtin_nanf("");
				else
					return static_cast<T>(__builtin_nan(""));
			}

			/* @DOC A NaN whose arithmetic raises invalid; each type has its own builtin, since a
			   conversion would quiet it. */
			static consteval auto signaling_nan(void) noexcept -> T requires ca::impl::is_float_format<T> {

				if constexpr (ca::impl::is_extended_float<T>)
					return ca::impl::extended_limits<ca::remove_cv<T>>::signaling_nan();
				else if constexpr (self::_is<float>)
					return __builtin_nansf("");
				else if constexpr (self::_is<double>)
					return __builtin_nans("");
				else
					return ca::impl::signaling_long_double<T>();
			}


		private:

			// -- private constants ------------------------------------------

			template <typename U>
			static constexpr bool _is = ca::is_same<ca::remove_cv<T>, U>;

	}; // struct limits

} // namespace ca

#endif // ca_primitives_limits_hpp
