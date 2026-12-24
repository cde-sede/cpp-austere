#ifndef ca_resources_parallel_impl_elements_hpp
#define ca_resources_parallel_impl_elements_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/declval.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/is_contiguous.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ELEMENTS -----------------------------------------------------------

	namespace impl {

		/* @DOC The elements of a contiguous range or of an array, for the length of a call. */
		template <ca::is_contiguous R>
		[[nodiscard]] constexpr auto elements(R& range) noexcept -> ca::borrowed_slice<ca::impl::element_of<R>> {
			return ca::borrowed_slice<ca::impl::element_of<R>>{range.data(), range.size()};
		}

		template <typename T, ca::usz N>
		[[nodiscard]] constexpr auto elements(T (&array)[N]) noexcept -> ca::borrowed_slice<T> {
			return ca::borrowed_slice<T>{array, N};
		}

		template <typename R>
		concept has_elements = requires (R& range) {
			ca::impl::elements(range);
		};

		/* @DOC A reference to an element of R, const when R only gives const access. */
		template <ca::impl::has_elements R>
		using element_reference = decltype(*ca::impl::elements(ca::declval<R&>()).data());

	} // namespace impl

} // namespace ca

#endif // ca_resources_parallel_impl_elements_hpp
