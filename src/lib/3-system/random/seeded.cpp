#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "3-system/random/getentropy.hpp"
#include "3-system/random/seeded.hpp"


[[nodiscard]] auto ca::random::seeded(void) noexcept -> ca::result<ca::random::generator> {

	ca::byte entropy[32] = {};
	const auto drawn = ca::sys::getentropy(entropy);
	if (!drawn) [[unlikely]]
		return drawn.propagate();
	ca::u64 words[4] = {0U, 0U, 0U, 0U};
	for (ca::usz i = 0U; i < 32U; ++i)
		words[i / 8U] |= static_cast<ca::u64>(entropy[i]) << (8U * (i % 8U));
	return ca::random::generator::from_state(words[0], words[1], words[2], words[3]);
}
