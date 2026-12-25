#ifndef ca_collections_matrix_impl_eliminate_hpp
#define ca_collections_matrix_impl_eliminate_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/math/fabs.hpp"
#include "1-primitives/utility/swap.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ELIMINATE ----------------------------------------------------------

	namespace impl {

		/* @DOC Gaussian elimination with partial pivoting: a, N by N, becomes upper triangular, the
		   same row operations going to b, N by K; both column after column. determinant is a's.
		   False at a column without a usable pivot: a is singular (determinant 0) or holds a NaN
		   (NaN). */
		template <ca::usz N, ca::usz K, typename T>
		[[nodiscard]] constexpr auto eliminate(T* const a, T* const b, T& determinant) noexcept -> bool {

			determinant = T{1};
			for (ca::usz k = 0U; k < N; ++k) {
				ca::usz pivot = k;
				T largest = ca::math::fabs(a[k * N + k]);
				for (ca::usz r = k + 1U; r < N; ++r) {
					const T magnitude = ca::math::fabs(a[k * N + r]);
					if (magnitude > largest) {
						largest = magnitude;
						  pivot = r;
					}
				}
				if (!(largest > T{0})) {
					determinant = largest;
					return false;
				}
				if (pivot != k) {
					for (ca::usz c = k; c < N; ++c)
						ca::swap(a[c * N + k], a[c * N + pivot]);
					for (ca::usz c = 0U; c < K; ++c)
						ca::swap(b[c * N + k], b[c * N + pivot]);
					determinant = -determinant;
				}
				determinant *= a[k * N + k];
				for (ca::usz r = k + 1U; r < N; ++r)
					a[k * N + r] /= a[k * N + k];
				for (ca::usz c = k + 1U; c < N; ++c)
					for (ca::usz r = k + 1U; r < N; ++r)
						a[c * N + r] -= a[k * N + r] * a[c * N + k];
				for (ca::usz c = 0U; c < K; ++c)
					for (ca::usz r = k + 1U; r < N; ++r)
						b[c * N + r] -= a[k * N + r] * b[c * N + k];
			}
			return true;
		}

		/* @DOC Solves the triangular system eliminate left, b becoming the solution. */
		template <ca::usz N, ca::usz K, typename T>
		constexpr auto substitute(const T* const a, T* const b) noexcept -> void {
			for (ca::usz c = 0U; c < K; ++c)
				for (ca::usz k = N; k-- > 0U;) {
					b[c * N + k] /= a[k * N + k];
					for (ca::usz r = 0U; r < k; ++r)
						b[c * N + r] -= a[k * N + r] * b[c * N + k];
				}
		}

	} // namespace impl

} // namespace ca

#endif // ca_collections_matrix_impl_eliminate_hpp
