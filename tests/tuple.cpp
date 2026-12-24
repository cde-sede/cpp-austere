// expect: exit 0
// link: both
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/is_trivially_copyable.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/tuple.hpp"
#include "4-lifecycle/unique.hpp"

struct flag final {
	bool operator==(const flag&) const noexcept = default;
};

using mixed = ca::tuple<int, char, double>;

static_assert(mixed::SIZE == 3U && ca::tuple<>::SIZE == 0U);
static_assert(ca::is_same<mixed::element<0U>, int> && ca::is_same<mixed::element<2U>, double>);
static_assert(ca::is_trivially_copyable<mixed> && sizeof(ca::tuple<int, int>) == 2U * sizeof(int));
static_assert(mixed{1, 'b', 2.5}.get<1U>() == 'b' && mixed{1, 'b', 2.5} == mixed{1, 'b', 2.5});
static_assert(mixed{1, 'b', 2.5} != mixed{1, 'c', 2.5} && ca::tuple<>{} == ca::tuple<>{});
static_assert(ca::is_same<decltype(ca::tuple{1, 'b'}), ca::tuple<int, char>>);
static_assert(ca::tuple<flag, int>{flag{}, 4}.get<1U>() == 4);

template <typename T, ca::usz I>
concept has_element = requires (T& t) { t.template get<I>(); };

static_assert(has_element<mixed, 2U> && !has_element<mixed, 3U> && !has_element<ca::tuple<>, 0U>);

auto main(void) -> int {
	auto owned = ca::unique<int>::make(7);
	if (!owned)
		return 1;
	ca::tuple<int, ca::unique<int>> both{3, *ca::move(owned)};
	both.get<0U>() = 4;
	auto moved = ca::move(both);
	const auto& view = moved;
	if (view.get<0U>() != 4 || *view.get<1U>() != 7)
		return 2;
	ca::unique<int> taken = ca::move(moved).get<1U>();
	return *taken == 7 && taken.cleanup() ? 0 : 3;
}
