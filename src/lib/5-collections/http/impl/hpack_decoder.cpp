#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/move_bytes.hpp"
#include "1-primitives/numeric/min.hpp"
#include "5-collections/http/impl/hpack_decoder.hpp"
#include "5-collections/http/impl/huffman.hpp"
#include "5-collections/http/impl/static_table.hpp"


ca::http::impl::hpack_decoder::hpack_decoder(void) noexcept
: _data{nullptr}, _data_end{nullptr}, _limit{MAX_SIZE}, _size{0U}, _first{0U}, _count{0U}, _text_end{0U}, _entries{} {
}


// -- BLOCK ------------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::hpack_decoder::decode(const ca::span<const ca::byte> block, ca::http::impl::field_list& list) noexcept -> bool {

	          _data = block.data();
	      _data_end = _data + block.size();
	    list._count = 0U;
	     list._used = 0U;
	     list._size = 0U;
	list._too_large = false;
	bool resizable = true;
	while (_data != _data_end) {
		const ca::byte first = *_data;
		const bool indexed = (first & 0x80U) != 0U;
		const bool remembered = !indexed && (first & 0x40U) != 0U;
		const bool resizes = !indexed && !remembered && (first & 0x20U) != 0U;
		ca::usz value = 0U;
		if (!this->_number(indexed ? 7U : (remembered ? 6U : (resizes ? 5U : 4U)), value))
			return false;
		if (resizes) {
			if (!resizable || value > MAX_SIZE)
				return false;
			_limit = value;
			this->_shrink(_limit);
			continue;
		}
		resizable = false;
		if (!indexed) {
			if (!this->_literal(value, remembered, list))
				return false;
			continue;
		}
		ca::sv::str name{};
		ca::sv::str text{};
		if (!this->_find(value, name, text))
			return false;
		if (!list._too_large && name.size() + text.size() <= list._max_text - list._used) {
			char* const at = list._text + list._used;
			ca::copy_bytes(at, name.data(), name.size());
			ca::copy_bytes(at + name.size(), text.data(), text.size());
			this->_add(ca::sv::str{at, name.size()}, ca::sv::str{at + name.size(), text.size()}, list);
		}
		else
			list._too_large = true;
	}
	return true;
}

/* Adds a field whose text is at the end of what the list holds. */
auto ca::http::impl::hpack_decoder::_add(const ca::sv::str name, const ca::sv::str value, ca::http::impl::field_list& list) noexcept -> void {

	list._size += name.size() + value.size() + ENTRY_COST;
	if (list._count == list._max_fields || list._size > list._max_text) {
		list._too_large = true;
		return;
	}
	list._fields[list._count++] = ca::http::field{name, value};
	list._used += name.size() + value.size();
}

/* A field spelled out; one the list has no room for is still remembered. */
[[nodiscard]] auto ca::http::impl::hpack_decoder::_literal(const ca::usz index, const bool remembered, ca::http::impl::field_list& list) noexcept -> bool {

	const ca::byte* const start = _data;
	char* out = list._text + list._used;
	ca::usz room = list._too_large ? 0U : list._max_text - list._used;
	ca::usz name = 0U;
	ca::usz value = 0U;
	if (!this->_read(index, out, room, name, value))
		return false;
	if (name > room || value > room - name) {
		list._too_large = true;

		_data = start;
		  out = _spill;
		 room = sizeof(_spill);
		if (!this->_read(index, out, room, name, value))
			return false;
	}
	else
		this->_add(ca::sv::str{out, name}, ca::sv::str{out + name, value}, list);
	if (!remembered)
		return true;
	if (name > MAX_SIZE || value > MAX_SIZE || name + value + ENTRY_COST > _limit)
		this->_shrink(0U);
	else
		this->_remember(ca::sv::str{out, name}, ca::sv::str{out + name, value});
	return true;
}

/* A name, spelled out when index is 0, then a value, one after the other in out; only the sizes are
   right when room is too small. */
[[nodiscard]] auto ca::http::impl::hpack_decoder::_read(const ca::usz index, char* const out, const ca::usz room, ca::usz& name, ca::usz& value) noexcept -> bool {

	if (index == 0U) {
		if (!this->_string(out, room, name))
			return false;
	}
	else {
		ca::sv::str known{};
		ca::sv::str unused{};
		if (!this->_find(index, known, unused))
			return false;
		name = known.size();
		ca::copy_bytes(out, known.data(), ca::min(name, room));
	}
	const ca::usz taken = ca::min(name, room);
	return this->_string(out + taken, room - taken, value);
}


// -- PRIMITIVES -------------------------------------------------------------

/* An integer whose first bits are the low prefix bits of the next byte, which exists. */
[[nodiscard]] auto ca::http::impl::hpack_decoder::_number(const ca::u32 prefix, ca::usz& value) noexcept -> bool {

	const ca::u32 most = (1U << prefix) - 1U;
	value = *_data++ & most;
	if (value < most)
		return true;
	for (ca::u32 shift = 0U; shift < 28U; shift += 7U) {
		if (_data == _data_end)
			return false;
		const ca::byte next = *_data++;
		value += static_cast<ca::usz>(next & 0x7FU) << shift;
		if ((next & 0x80U) == 0U)
			return true;
	}
	return false;
}

[[nodiscard]] auto ca::http::impl::hpack_decoder::_string(char* const out, const ca::usz room, ca::usz& size) noexcept -> bool {

	if (_data == _data_end)
		return false;
	const bool coded = (*_data & 0x80U) != 0U;
	ca::usz length = 0U;
	if (!this->_number(7U, length) || length > static_cast<ca::usz>(_data_end - _data))
		return false;
	const ca::span<const ca::byte> bytes{_data, length};
	_data += length;
	if (coded)
		return ca::http::impl::huffman_decode(bytes, out, room, size);
	size = length;
	ca::copy_bytes(out, bytes.data(), ca::min(size, room));
	return true;
}


// -- TABLE ------------------------------------------------------------------

/* Entries past the static table are the remembered ones, the latest first. */
[[nodiscard]] auto ca::http::impl::hpack_decoder::_find(const ca::usz index, ca::sv::str& name, ca::sv::str& value) const noexcept -> bool {

	if (index == 0U || index > ca::http::impl::STATIC_FIELDS + _count)
		return false;
	if (index <= ca::http::impl::STATIC_FIELDS) {
		const ca::http::field& known = ca::http::impl::static_field(index);
		 name = known.name();
		value = known.value();
		return true;
	}
	const entry& found = _entries[(_first + _count - (index - ca::http::impl::STATIC_FIELDS)) % MAX_ENTRIES];
	 name = ca::sv::str{_text + found._at, found._name};
	value = ca::sv::str{_text + found._at + found._name, found._value};
	return true;
}

/* Forgets the oldest entries until those left cost limit at most. */
auto ca::http::impl::hpack_decoder::_shrink(const ca::usz limit) noexcept -> void {

	while (_size > limit) {
		const entry& oldest = _entries[_first];
		_size -= oldest._name + oldest._value + ENTRY_COST;
		_first = (_first + 1U) % MAX_ENTRIES;
		--_count;
	}
	if (_count == 0U)
		_text_end = 0U;
}

/* Text is appended; when its end is reached, what is still remembered moves back to the start. */
auto ca::http::impl::hpack_decoder::_remember(const ca::sv::str name, const ca::sv::str value) noexcept -> void {

	const ca::usz size = name.size() + value.size();
	this->_shrink(_limit - size - ENTRY_COST);
	if (_text_end + size > sizeof(_text)) {
		const ca::u32 start = _entries[_first]._at;
		ca::move_bytes(_text, _text + start, _text_end - start);
		_text_end -= start;
		for (ca::usz i = 0U; i < _count; ++i)
			_entries[(_first + i) % MAX_ENTRIES]._at -= start;
	}
	ca::copy_bytes(_text + _text_end, name.data(), name.size());
	ca::copy_bytes(_text + _text_end + name.size(), value.data(), value.size());
	_entries[(_first + _count) % MAX_ENTRIES] = entry{static_cast<ca::u32>(_text_end), static_cast<ca::u32>(name.size()), static_cast<ca::u32>(value.size())};
	_text_end += size;
	    _size += size + ENTRY_COST;
	++_count;
}
