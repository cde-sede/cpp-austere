#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/math/impl/math_status.hpp"


auto ca::sys::impl::set_math_error(const ca::math::impl::status s) noexcept -> void {

	if (s == ca::math::impl::status::domain)
		ca::sys::set_last_error(ca::errc::out_of_domain);
	else if (s != ca::math::impl::status::none)
		ca::sys::set_last_error(ca::errc::out_of_range);
}
