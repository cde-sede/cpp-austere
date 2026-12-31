// expect: exit 0
#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/i8.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/random/generator.hpp"
#include "3-system/random/seeded.hpp"

static_assert(__is_trivially_copyable(ca::random::generator) && sizeof(ca::random::generator) == 32U);

constexpr auto reference(void) noexcept -> bool {

	auto generator = ca::random::generator::from_state(1U, 2U, 3U, 4U);
	const ca::u64 expected[10] = {41943041U, 58720359U, 3588806011781223U, 3591011842654386U, 9228616714210784205U, 9973669472204895162U,
		14011001112246962877U, 12406186145184390807U, 15849039046786891736U, 10450023813501588000U};
	for (const ca::u64 value : expected) {
		if (generator.next() != value)
			return false;
	}
	ca::random::generator seeded{42U};
	const ca::u64 after_seed[4] = {15021278609987233951U, 5881210131331364753U, 18149643915985481100U, 12933668939759105464U};
	for (const ca::u64 value : after_seed) {
		if (seeded.next() != value)
			return false;
	}
	ca::random::generator again{42U};
	auto copy = ca::random::generator::from_state(again.state(0U), again.state(1U), again.state(2U), again.state(3U));
	const auto zero = ca::random::generator::from_state(0U, 0U, 0U, 0U);
	return copy.next() == after_seed[0] && zero.state(0U) == ca::random::generator{0U}.state(0U) && (zero.state(0U) | zero.state(1U)) != 0U
		&& ca::random::generator{1U}.next() != ca::random::generator{2U}.next();
}

static_assert(reference());

constexpr auto jumps(void) noexcept -> bool {

	ca::random::generator first{7U};
	ca::random::generator forked = first.fork();
	ca::random::generator same{7U};
	if (forked.next() != same.next() || first.state(0U) == same.state(0U))
		return false;
	ca::random::generator jumped{7U};
	jumped.jump();
	return jumped.next() == first.next() && jumped.state(3U) == first.state(3U);
}

static_assert(jumps());

constexpr auto ranges(void) noexcept -> bool {

	ca::random::generator generator{2027U};
	for (int i = 0; i < 2000; ++i) {
		if (generator.below(7U) >= 7U || generator.below(1U) != 0U)
			return false;
		const int die = generator.between(1, 6);
		const ca::i8 small = generator.between(ca::i8{-128}, ca::i8{127});
		const ca::i64 wide = generator.between(ca::i64{-5}, ca::i64{-3});
		const ca::u8 fixed = generator.between(ca::u8{200U}, ca::u8{200U});
		static_cast<void>(small);
		if (die < 1 || die > 6 || wide < -5 || wide > -3 || fixed != 200U)
			return false;
		const ca::f64 unit = generator.uniform();
		const ca::f32 narrow = generator.uniform<ca::f32>();
		const ca::f64 scaled = generator.uniform(10.0, 20.0);
		if (unit < 0.0 || unit >= 1.0 || narrow < 0.0F || narrow >= 1.0F || scaled < 10.0 || scaled >= 20.0)
			return false;
		if (generator.chance(0.0) || !generator.chance(1.0))
			return false;
	}
	static_cast<void>(generator.between(~ca::u64{0U} - 1U, ~ca::u64{0U}));
	static_cast<void>(generator.between(ca::u64{0U}, ~ca::u64{0U}));
	return true;
}

static_assert(ranges());

auto main(void) -> int {
	ca::random::generator generator{99U};
	ca::usz counts[6] = {};
	for (int i = 0; i < 600000; ++i)
		++counts[generator.below(6U)];
	for (const ca::usz count : counts) {
		if (count < 98500U || count > 101500U)
			return 1;
	}
	ca::usz edges[3] = {};
	for (int i = 0; i < 300000; ++i)
		++edges[generator.between(ca::i64{-1}, ca::i64{1}) + 1];
	if (edges[0] < 98500U || edges[0] > 101500U || edges[2] < 98500U || edges[2] > 101500U)
		return 2;
	ca::f64 sum = 0.0;
	ca::usz heads = 0U;
	for (int i = 0; i < 100000; ++i) {
		 sum += generator.uniform();
		heads += generator.chance(0.25) ? 1U : 0U;
	}
	if (sum < 49500.0 || sum > 50500.0 || heads < 24300U || heads > 25700U)
		return 3;

	ca::byte bytes[21] = {};
	ca::random::generator filler{5U};
	ca::random::generator twin{5U};
	filler.fill(bytes);
	const ca::u64 first = twin.next();
	static_cast<void>(twin.next());
	const ca::u64 third = twin.next();
	for (ca::usz i = 0U; i < 8U; ++i) {
		if (bytes[i] != static_cast<ca::byte>(first >> (8U * i)))
			return 4;
	}
	if (bytes[20] != static_cast<ca::byte>(third >> 32U) || filler.next() != twin.next())
		return 5;
	filler.fill(ca::span<ca::byte>{});
	if (filler.next() != twin.next())
		return 6;

	auto one = ca::random::seeded();
	auto other = ca::random::seeded();
	if (!one || !other)
		return 7;
	return one->next() != other->next() || one->next() != other->next() ? 0 : 8;
}
