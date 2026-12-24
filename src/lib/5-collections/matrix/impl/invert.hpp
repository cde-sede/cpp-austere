#ifndef ca_collections_matrix_impl_invert_hpp
#define ca_collections_matrix_impl_invert_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/math/fabs.hpp"
#include "1-primitives/utility/swap.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- INVERT -------------------------------------------------------------

	namespace impl {

		/* @DOC Gauss-Jordan elimination by columns, the pivot the largest left in its row: the
		   operations turning a, N by N, into the identity turn b, the identity, into its inverse.
		   Whole columns at a time, contiguous here, so they vectorize where rows would not. False
		   when a is singular or holds a NaN at a pivot. */
		template <ca::usz N, typename T>
		[[nodiscard]] constexpr auto invert(T* const a, T* const b) noexcept -> bool {

			for (ca::usz k = 0U; k < N; ++k) {
				ca::usz pivot = k;
				T largest = ca::math::fabs(a[k * N + k]);
				for (ca::usz c = k + 1U; c < N; ++c) {
					const T magnitude = ca::math::fabs(a[c * N + k]);
					if (magnitude > largest) {
						largest = magnitude;
						  pivot = c;
					}
				}
				if (!(largest > T{0}))
					return false;
				if (pivot != k) {
					for (ca::usz r = 0U; r < N; ++r)
						ca::swap(a[k * N + r], a[pivot * N + r]);
					for (ca::usz r = 0U; r < N; ++r)
						ca::swap(b[k * N + r], b[pivot * N + r]);
				}
				const T divisor = a[k * N + k];
				T left[N] = {};
				T right[N] = {};
				for (ca::usz r = 0U; r < N; ++r)
					left[r] = a[k * N + r] / divisor;
				for (ca::usz r = 0U; r < N; ++r)
					right[r] = b[k * N + r] / divisor;
				for (ca::usz c = 0U; c < N; ++c) {
					const T factor = c == k ? T{0} : a[c * N + k];
					T* const reduced = a + c * N;
					T* const inverse = b + c * N;
					for (ca::usz r = 0U; r < N; ++r)
						reduced[r] -= left[r] * factor;
					for (ca::usz r = 0U; r < N; ++r)
						inverse[r] -= right[r] * factor;
				}
				for (ca::usz r = 0U; r < N; ++r)
					a[k * N + r] = left[r];
				for (ca::usz r = 0U; r < N; ++r)
					b[k * N + r] = right[r];
			}
			return true;
		}

	} // namespace impl

} // namespace ca

#endif // ca_collections_matrix_impl_invert_hpp
