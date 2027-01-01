#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "5-collections/tls/impl/certificate_store.hpp"
#include "5-collections/tls/impl/server_name.hpp"


namespace {

	using certificate = ca::tls::impl::certificate;

	constexpr ca::usz MAX_CHAIN = 40U;
	constexpr ca::usz MAX_PATH = 8U;
	constexpr ca::usz MAX_SIGNATURES = 128U;

	[[nodiscard]] auto same(const ca::span<const ca::byte> a, const ca::span<const ca::byte> b) noexcept -> bool {

		if (a.size() != b.size())
			return false;
		for (ca::usz i = 0U; i < a.size(); ++i)
			if (a[i] != b[i])
				return false;
		return true;
	}

} // namespace


namespace ca::tls::impl {

	/* What a path is looked for with: the certificates of the chain, which of them are in the path,
	   the path itself, the server's first, and how many signatures were checked, so that a chain made
	   to cost does not. */
	struct certificate_store::path final {
			using self = ca::tls::impl::certificate_store::path;

			certificate _sent[MAX_CHAIN];
			bool _used[MAX_CHAIN];
			ca::usz _count;
			const certificate* _found[MAX_PATH];
			ca::usz _size;
			ca::usz _signatures;

			[[nodiscard]] auto signed_by(const certificate& below, const certificate& above) noexcept -> bool {

				if (!same(below._issuer, above._subject) || _signatures == MAX_SIGNATURES)
					return false;
				++_signatures;
				return below.is_signed_by(above);
			}

			/* The judgment of the path, whose last certificate is of the store. */
			[[nodiscard]] auto judged(const ca::sv::str name, const ca::i64 now) const noexcept -> ca::result<void, ca::tls::alert> {

				const certificate& leaf = *_found[0];
				bool good = !leaf._has_usage || (leaf._usage & certificate::SIGNS) != 0U;
				good = good && (!leaf._has_purposes || leaf._serves) && leaf.is_for(name) && leaf.has_usable_key();
				ca::usz authorities = 0U;
				for (ca::usz i = 0U; i < _size; ++i) {
					const certificate& one = *_found[i];
					good = good && !one._has_unknown_critical;
					good = good && (one._is_authority || (one._permitted.empty() && one._excluded.empty()));
					if (i == 0U)
						continue;
					const bool last = i == _size - 1U;
					good = good && (one._is_authority || (last && !one._has_extensions));
					good = good && (!one._has_usage || (one._usage & certificate::SIGNS_CERTIFICATES) != 0U);
					good = good && (last || !one._has_purposes || one._serves);
					good = good && (!one._has_path_limit || authorities <= one._path_limit);
					for (ca::usz below = 0U; below < i; ++below)
						good = good && ((below != 0U && _found[below]->is_self_issued()) || one.allows(*_found[below]));
					if (!one.is_self_issued())
						++authorities;
				}
				if (!good)
					return ca::failure{ca::tls::alert::bad_certificate};
				for (ca::usz i = 0U; i < _size; ++i)
					if (now < _found[i]->_not_before || now > _found[i]->_not_after)
						return ca::failure{ca::tls::alert::certificate_expired};
				return ca::result<void, ca::tls::alert>{};
			}

	}; // struct path

} // namespace ca::tls::impl


[[nodiscard]] auto ca::tls::impl::certificate_store::add(const ca::span<const ca::byte> der) noexcept -> ca::result<void> {

	ca::tls::impl::certificate read;
	if (!ca::tls::impl::certificate::read(der, read))
		return ca::failure{ca::errc::invalid_argument};
	const auto block = ca::heap{}.allocate(sizeof(node) + der.size(), alignof(node));
	if (!block) [[unlikely]]
		return block.propagate();
	node* const made = static_cast<node*>(block->data());
	ca::byte* const copy = static_cast<ca::byte*>(block->data()) + sizeof(node);
	ca::copy_bytes(copy, der.data(), der.size());
	made->_next = _first;
	made->_size = der.size();
	(void)ca::tls::impl::certificate::read(ca::span<const ca::byte>{copy, der.size()}, made->_certificate);
	_first = made;
	return ca::result<void>{};
}

auto ca::tls::impl::certificate_store::end(void) noexcept -> void {
	while (_first != nullptr) {
		node* const next = _first->_next;
		ca::heap{}.deallocate(ca::allocation{_first, sizeof(node) + _first->_size}, alignof(node));
		_first = next;
	}
}

[[nodiscard]] auto ca::tls::impl::certificate_store::_extend(path& found, const ca::sv::str name, const ca::i64 now, ca::tls::alert& why) const noexcept -> bool {

	const ca::tls::impl::certificate& last = *found._found[found._size - 1U];
	const auto ends = [&found, &why, name, now](void) noexcept -> bool {
		const auto judged = found.judged(name, now);
		if (!judged && why == ca::tls::alert::unknown_ca)
			why = judged.error();
		return static_cast<bool>(judged);
	};
	for (const node* one = _first; one != nullptr; one = one->_next)
		if (same(one->_certificate._whole, last._whole) && ends())
			return true;
	if (found._size == MAX_PATH)
		return false;
	++found._size;
	for (const node* one = _first; one != nullptr; one = one->_next) {
		found._found[found._size - 1U] = &one->_certificate;
		if (found.signed_by(last, one->_certificate) && ends())
			return true;
	}
	for (ca::usz i = 1U; i < found._count; ++i) {
		if (found._used[i] || !found.signed_by(last, found._sent[i]))
			continue;
		                found._used[i] = true;
		found._found[found._size - 1U] = &found._sent[i];
		if (this->_extend(found, name, now, why))
			return true;
		found._used[i] = false;
	}
	--found._size;
	return false;
}

[[nodiscard]] auto ca::tls::impl::certificate_store::judge(const ca::borrowed_slice<const ca::span<const ca::byte>> chain, const ca::sv::str name, const ca::i64 now, ca::tls::impl::certificate& leaf) const noexcept -> ca::result<void, ca::tls::alert> {

	if (chain.empty() || chain.size() > MAX_CHAIN || !ca::tls::impl::is_server_name(name))
		return ca::failure{ca::tls::alert::bad_certificate};
	path found{};
	for (const ca::span<const ca::byte> der : chain)
		if (!ca::tls::impl::certificate::read(der, found._sent[found._count++]))
			return ca::failure{ca::tls::alert::bad_certificate};
	found._found[0] = &found._sent[0];
	    found._size = 1U;
	ca::tls::alert why = ca::tls::alert::unknown_ca;
	if (!this->_extend(found, name, now, why))
		return ca::failure{why};
	leaf = found._sent[0];
	return ca::result<void, ca::tls::alert>{};
}
