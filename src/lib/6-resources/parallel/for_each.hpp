#ifndef ca_resources_parallel_for_each_hpp
#define ca_resources_parallel_for_each_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/invoke_result.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/traits/is_void.hpp"
#include "1-primitives/traits/remove_reference.hpp"
#include "2-vocabulary/result.hpp"
#include "6-resources/parallel/for_range.hpp"
#include "6-resources/parallel/impl/elements.hpp"
#include "6-resources/parallel/impl/place.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PARALLEL -----------------------------------------------------------

	namespace parallel {


		// -- FOR EACH -------------------------------------------------------

		/* @DOC body(element) for each element of range, an array or anything contiguous
		   (dynamic_array, slices, spans), by reference, in no order overall. body returns void or
		   result<void>; as for_range otherwise. */
		template <ca::parallel::is_place P, typename R, typename F>
		requires ca::impl::has_elements<ca::remove_reference<R>> && ca::is_invocable<F&, ca::impl::element_reference<ca::remove_reference<R>>>
		[[nodiscard]] auto for_each(P& place, R&& range, F&& body) noexcept -> ca::result<void> {

			const auto elements = ca::impl::elements(range);
			auto* const data = elements.data();
			return ca::parallel::for_range(place, 0U, elements.size(), [&body, data](const ca::usz begin, const ca::usz end) noexcept -> ca::result<void> {
				for (ca::usz i = begin; i < end; ++i) {
					if constexpr (ca::is_void<ca::invoke_result<F&, ca::impl::element_reference<ca::remove_reference<R>>>>)
						body(data[i]);
					else {
						const ca::result<void> ran = body(data[i]);
						if (!ran) [[unlikely]]
							return ran;
					}
				}
				return {};
			});
		}

	} // namespace parallel

} // namespace ca

#endif // ca_resources_parallel_for_each_hpp
