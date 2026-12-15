// expect: error constraints not satisfied|constraint|template constraint failure
// ca::atomic of a struct with padding is rejected: a compare-exchange compares the padding
// bytes too, so it could fail forever.
#include "ca/atomic.hpp"
#include "ca/integers.hpp"

struct padded final {
	ca::u8 _tag;
	ca::u32 _value;
};

auto main(void) -> int {
	ca::atomic<padded> p{};
	return p.load()._tag;
}
