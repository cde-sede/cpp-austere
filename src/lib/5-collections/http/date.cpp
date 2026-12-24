#include "1-primitives/integers/i32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "3-system/time/utc_time.hpp"
#include "5-collections/http/date.hpp"


ca::http::date::date(const ca::i64 seconds) noexcept
: _text{} {

	ca::copy_bytes(_text, "Thu, 01 Jan 1970 00:00:00 GMT", SIZE);
	const auto time = ca::sys::utc_time(seconds);
	if (!time || time->year() < 0 || time->year() > 9999) [[unlikely]]
		return;
	const auto digits = [this](const ca::usz at, const ca::i32 value) noexcept -> void {
		     _text[at] = static_cast<char>('0' + value / 10);
		_text[at + 1U] = static_cast<char>('0' + value % 10);
	};
	ca::copy_bytes(_text, &"SunMonTueWedThuFriSat"[time->weekday() * 3], 3U);
	digits(5U, time->day());
	ca::copy_bytes(_text + 8U, &"JanFebMarAprMayJunJulAugSepOctNovDec"[(time->month() - 1) * 3], 3U);
	digits(12U, time->year() / 100);
	digits(14U, time->year() % 100);
	digits(17U, time->hour());
	digits(20U, time->minute());
	digits(23U, time->second());
}
