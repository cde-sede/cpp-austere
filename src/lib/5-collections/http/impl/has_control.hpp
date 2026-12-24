#ifndef ca_collections_http_impl_has_control_hpp
#define ca_collections_http_impl_has_control_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/simd/load.hpp"
#include "1-primitives/simd/mask_of.hpp"
#include "1-primitives/simd/vec.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- HAS CONTROL --------------------------------------------------------

	/* @DOC Whether text holds a byte a field value may not: a control character other than a tab
	   (CR, LF and NUL among them). 16 bytes per step where vectors are on. */
	[[nodiscard]] inline auto has_control(const ca::sv::str text) noexcept -> bool {

		const char* const data = text.data();
		const ca::usz size = text.size();
		ca::usz at = 0U;
#if ca_target_feature(sse2)
		using bytes = ca::simd::vec<ca::u8, 16U>;
		for (; size - at >= 16U; at += 16U) {
			bytes v;
			ca::simd::load(data + at, v);
			if (ca::simd::mask_of(((v < 0x20U) & (v != 0x09U)) | (v == 0x7FU)).any())
				return true;
		}
#endif
		for (; at < size; ++at) {
			const ca::u8 c = static_cast<ca::u8>(data[at]);
			if ((c < 0x20U && c != 0x09U) || c == 0x7FU)
				return true;
		}
		return false;
	}

} // namespace ca::http::impl

#endif // ca_collections_http_impl_has_control_hpp
