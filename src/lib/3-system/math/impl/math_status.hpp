/* @DOC The status of a correctly rounded function as errno: what libca_runtime's transcendental
   libm symbols report. */
#ifndef ca_system_math_impl_math_status_hpp
#define ca_system_math_impl_math_status_hpp

#include "1-primitives/math/impl/functions.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- MATH STATUS --------------------------------------------------------

	namespace sys::impl {

		/* @DOC errc::out_of_domain (EDOM) for a domain error, errc::out_of_range (ERANGE) for a
		   pole or a result out of range, as glibc's wrappers set them; errno untouched otherwise.
		   Out of line, so no includer inlines the thread-local write. */
		auto set_math_error(ca::math::impl::status s) noexcept -> void;

		/* @DOC f(args..., status), the status set as errno. */
		template <typename T, typename... P, typename... A>
		inline auto reported(T (*const f)(P...) noexcept, const A... args) noexcept -> T {

			ca::math::impl::status s = ca::math::impl::status::none;
			const T result = f(args..., s);
			ca::sys::impl::set_math_error(s);
			return result;
		}

	} // namespace sys::impl

} // namespace ca

#endif // ca_system_math_impl_math_status_hpp
