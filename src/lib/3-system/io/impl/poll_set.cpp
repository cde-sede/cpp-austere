#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/impl/native_descriptor.hpp"
#include "3-system/file/impl/native_object.hpp"
#include "3-system/io/epoll_events.hpp"
#include "3-system/io/impl/afd.hpp"
#include "3-system/io/impl/epoll_control.hpp"
#include "3-system/io/impl/poll_set.hpp"
#include "3-system/memory/free.hpp"
#include "3-system/memory/mallocarray.hpp"
#include "3-system/sync/mutex.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"

#if ca_platform(windows)

#include "3-system/error/impl/windows_error.hpp"
#include "3-system/file/impl/handle_of.hpp"

#include <windows.h>

namespace ca {


	namespace sys {


		namespace impl {

			struct poll_set;

			/* @DOC A handle to the driver, shared by few sockets: canceling a request takes time in
			   proportion to those made through its handle. */
			struct afd_group final {
					using self = ca::sys::impl::afd_group;
					self* _next;
					void* _handle;
					ca::usz _watches;
			}; // struct afd_group

			/* @DOC A descriptor watched. _status comes first: a completion names the watch by it.
			   While _in_flight, the system may write to it: a removed one is freed only when what
			   was in flight has come back. */
			struct watch final {
					using self = ca::sys::impl::watch;
					ca::sys::impl::afd_status _status;
					ca::sys::impl::afd_request _request;
					ca::sys::impl::afd_socket _socket;
					ca::sys::impl::poll_set* _set;
					ca::sys::impl::afd_group* _group;
					self* _next;
					self* _next_queued;
					HANDLE _wait;
					ca::u64 _data;
					int _fd;
					ca::u32 _events;
					ca::u32 _armed;
					ca::u32 _muted;
					ca::atomic<bool> _posted;
					bool _in_flight;
					bool _queued;
					bool _removed;
			}; // struct watch

			/* @DOC _queue: the watches to ask about again before waiting. _edges: how many are watched
			   with edge. _never is an event nothing sets. _next: every set is in one list, for the
			   calls that tell of a descriptor. */
			struct poll_set final {
					using self = ca::sys::impl::poll_set;
					ca::sys::impl::native_object _object;
					HANDLE _port;
					HANDLE _never;
					ca::mutex _lock;
					ca::sys::impl::watch** _buckets;
					ca::usz _capacity;
					ca::usz _count;
					ca::usz _in_flight;
					ca::usz _edges;
					ca::sys::impl::watch* _queue;
					ca::sys::impl::afd_group* _groups;
					self* _next;
			}; // struct poll_set

		} // namespace impl

	} // namespace sys

} // namespace ca

  using set_type = ca::sys::impl::poll_set; // ns-leak: ignore
using watch_type = ca::sys::impl::watch; // ns-leak: ignore

namespace ev = ca::sys::epoll_events; // ns-leak: ignore

static_assert(sizeof(ca::sys::impl::afd_request) == 16U && sizeof(ca::sys::impl::afd_socket) == 16U);

static constexpr ca::usz FIRST_CAPACITY = 64U;
static constexpr ca::usz GROUP = 32U;
static constexpr ca::usz BATCH = 64U;
static constexpr ca::u32 FAILURES = ev::error | ev::hangup;
static constexpr ca::u32 REPORTED = ev::readable | ev::writable | ev::peer_closed;
static constexpr ca::u32 SUPPORTED = REPORTED | FAILURES | ev::urgent | ev::edge | ev::oneshot;

/* How often what no event announces is looked at, in milliseconds. */
static constexpr ULONG GLANCE = 20U;

/* Every set, under sets_lock, which is taken before the lock of a set. */
static constinit ca::mutex sets_lock; // file-state: ignore
static constinit set_type* sets = nullptr; // file-state: ignore

[[nodiscard]] static auto failed(const ca::error error) noexcept -> ca::failure<ca::error> {

	ca::sys::set_last_error(error);
	return ca::failure{error};
}

[[nodiscard]] static auto close_set(ca::sys::impl::native_object& object) noexcept -> ca::result<void>;

static constexpr ca::sys::impl::object_operations_table operations{nullptr, nullptr, nullptr, nullptr, &close_set};

[[nodiscard]] static auto set_of(const int fd) noexcept -> set_type* {

	ca::sys::impl::native_object* const object = ca::sys::impl::object_of(fd);
	return object != nullptr && object->_operations == &operations ? reinterpret_cast<set_type*>(object) : nullptr;
}


// -- TABLE ------------------------------------------------------------------

[[nodiscard]] static auto bucket_of(const set_type& s, const int fd) noexcept -> ca::usz {
	return (static_cast<ca::u32>(fd) * 0x9E3779B1U >> 7U) & (s._capacity - 1U);
}

[[nodiscard]] static auto find(const set_type& s, const int fd) noexcept -> watch_type* {

	for (watch_type* w = s._buckets[bucket_of(s, fd)]; w != nullptr; w = w->_next) {
		if (w->_fd == fd)
			return w;
	}
	return nullptr;
}

[[nodiscard]] static auto make_buckets(const ca::usz capacity) noexcept -> ca::result<watch_type**> {

	const auto block = ca::sys::mallocarray(capacity, sizeof(watch_type*));
	if (!block) [[unlikely]]
		return block.propagate();
	watch_type** const buckets = static_cast<watch_type**>(*block);
	for (ca::usz i = 0U; i < capacity; ++i)
		buckets[i] = nullptr;
	return buckets;
}

/* One more, in a table twice as large when it is full; one that cannot grow only gets slower. */
static auto insert(set_type& s, watch_type& w) noexcept -> void {

	if (s._count == s._capacity) {
		const auto grown = make_buckets(s._capacity * 2U);
		if (grown) [[likely]] {
			watch_type** const old = s._buckets;
			const ca::usz size = s._capacity;
			 s._buckets = *grown;
			s._capacity = size * 2U;
			for (ca::usz i = 0U; i < size; ++i) {
				for (watch_type* at = old[i]; at != nullptr;) {
					watch_type* const next = at->_next;
					const ca::usz bucket = bucket_of(s, at->_fd);
					         at->_next = s._buckets[bucket];
					s._buckets[bucket] = at;
					                at = next;
				}
			}
			ca::sys::free(old);
		}
	}
	const ca::usz bucket = bucket_of(s, w._fd);
	           w._next = s._buckets[bucket];
	s._buckets[bucket] = &w;
	++s._count;
}

static auto erase(set_type& s, watch_type& w) noexcept -> void {

	watch_type** link = &s._buckets[bucket_of(s, w._fd)];
	while (*link != &w)
		link = &(*link)->_next;
	*link = w._next;
	--s._count;
}


// -- REQUESTS ---------------------------------------------------------------

/* A group with room for one more, made when there is none. */
[[nodiscard]] static auto join_group(set_type& s) noexcept -> ca::result<ca::sys::impl::afd_group*> {

	for (ca::sys::impl::afd_group* group = s._groups; group != nullptr; group = group->_next) {
		if (group->_watches < GROUP) {
			++group->_watches;
			return group;
		}
	}
	const auto handle = ca::sys::impl::afd_open();
	if (!handle) [[unlikely]]
		return handle.propagate();
	const auto block = ca::sys::mallocarray(1U, sizeof(ca::sys::impl::afd_group));
	if (!block || ::CreateIoCompletionPort(*handle, s._port, 0U, 0U) == nullptr) [[unlikely]] {
		const ca::error error = block ? ca::sys::impl::windows_error() : block.error();
		if (block)
			ca::sys::free(*block);
		::CloseHandle(*handle);
		return ca::failure{error};
	}
	s._groups = ca::construct_at(static_cast<ca::sys::impl::afd_group*>(*block), s._groups, *handle, ca::usz{1U});
	return s._groups;
}

static auto destroy(watch_type& w) noexcept -> void {

	if (w._group != nullptr)
		--w._group->_watches;
	ca::sys::free(&w);
}

static auto enqueue(watch_type& w) noexcept -> void {

	if (w._queued)
		return;
	     w._queued = true;
	w._next_queued = w._set->_queue;
	w._set->_queue = &w;
}

static auto post(watch_type& w) noexcept -> void {

	w._posted.store<ca::memory_order::release>(true);
	::PostQueuedCompletionStatus(w._set->_port, 0U, 0U, reinterpret_cast<OVERLAPPED*>(&w._status));
}

static auto CALLBACK post_signaled(void* const argument, BOOLEAN) noexcept -> void { // trailing-return: ignore
	post(*static_cast<watch_type*>(argument));
}

/* After it returns the thread pool is done with w, a completion posted or not. */
static auto stop_waiting(watch_type& w) noexcept -> void {
	if (w._wait != nullptr)
		static_cast<void>(::UnregisterWaitEx(ca::exchange(w._wait, nullptr), INVALID_HANDLE_VALUE));
}

[[nodiscard]] static auto wanted_of(const watch_type& w) noexcept -> ca::u32 {
	return ((w._events & REPORTED) | FAILURES) & ~w._muted;
}

/* Whether w reported with oneshot, and waits for epoll_modify. */
[[nodiscard]] static auto is_disabled(const watch_type& w) noexcept -> bool {
	return w._muted == (REPORTED | FAILURES);
}

[[nodiscard]] static auto arm_object(watch_type& w, const ca::u32 wanted) noexcept -> bool {

	ca::sys::impl::native_object* const object = ca::sys::impl::object_of(w._fd);
	if (object == nullptr || object->_operations->_ready == nullptr) [[unlikely]]
		return false;
	if ((object->_operations->_ready(*object, wanted) & wanted) != 0U)
		post(w);
	else {
		void* const handle = object->_operations->_waitable(*object, wanted);
		if (handle == nullptr)
			return true;
		const bool announced = handle != ca::sys::impl::unannounced();
		if (::RegisterWaitForSingleObject(&w._wait, announced ? handle : w._set->_never, &post_signaled, &w, announced ? INFINITE : GLANCE, WT_EXECUTEONLYONCE) == 0) [[unlikely]] {
			w._wait = nullptr;
			return false;
		}
	}
	w._in_flight = true;
	++w._set->_in_flight;
	return true;
}

/* Asks for what w wants and has not been told, nothing being in flight; false when the system
   refuses. An object with nothing but muted bytes to read is not asked about: it would answer at
   once. */
[[nodiscard]] static auto arm(watch_type& w) noexcept -> bool {

	const ca::u32 wanted = wanted_of(w);
	w._posted.store<ca::memory_order::relaxed>(false);
	w._armed = wanted;
	if (is_disabled(w) || (w._group == nullptr && (wanted & FAILURES) != FAILURES))
		return true;
	if (w._group == nullptr)
		return ((w._muted & ev::readable) != 0U && (wanted & REPORTED) == 0U) || arm_object(w, wanted);
	  w._request._timeout = ca::sys::impl::afd_forever;
	    w._request._count = 1U;
	w._request._exclusive = 0U;
	    w._socket._events = ca::sys::impl::to_afd(wanted);
	    w._socket._status = 0;
	if (!ca::sys::impl::afd_poll(w._group->_handle, nullptr, true, w._status, w._request, sizeof(w._request) + sizeof(w._socket)))
		return false;
	w._in_flight = true;
	++w._set->_in_flight;
	return true;
}

/* Makes what is in flight for w come back, or, when it never left, gives it up; w is asked about
   again then, unless it was removed. */
static auto recall(watch_type& w) noexcept -> void {

	if (w._group != nullptr) {
		ca::sys::impl::afd_cancel(w._group->_handle, w._status);
		return;
	}
	stop_waiting(w);
	if (!w._posted.load<ca::memory_order::acquire>()) {
		w._in_flight = false;
		--w._set->_in_flight;
	}
}

/* Takes a new answer into account; another thread may be waiting on the port. */
[[nodiscard]] static auto refresh(watch_type& w) noexcept -> bool {

	if (w._in_flight) {
		if (w._group != nullptr && (wanted_of(w) & ~w._armed) == 0U)
			return true;
		recall(w);
	}
	return w._in_flight || w._queued || arm(w);
}


/* Takes w out; it is freed now, or when the system is done with it. */
static auto drop(set_type& s, watch_type& w) noexcept -> void {

	erase(s, w);
	s._edges -= (w._events & ev::edge) != 0U ? 1U : 0U;
	w._removed = true;
	if (w._in_flight)
		recall(w);
	if (!w._in_flight && !w._queued)
		destroy(w);
}


// -- NEWS OF DESCRIPTORS ----------------------------------------------------

/* What was told of events on fd is out of date: their next occurrence is news again. */
static auto unmute(const int fd, const ca::u32 events) noexcept -> void {

	sets_lock.lock();
	for (set_type* s = sets; s != nullptr; s = s->_next) {
		s->_lock.lock();
		watch_type* const w = s->_edges != 0U ? find(*s, fd) : nullptr;
		if (w != nullptr && (w->_events & ev::edge) != 0U && !is_disabled(*w) && (w->_muted & events) != 0U) {
			w->_muted &= ~(events | ((events & ev::readable) != 0U ? ev::peer_closed : 0U));
			if (!refresh(*w)) [[unlikely]]
				enqueue(*w);
		}
		s->_lock.unlock();
	}
	sets_lock.unlock();
}

/* fd is about to be closed: no set watches it any more. */
static auto forget(const int fd) noexcept -> void {

	sets_lock.lock();
	for (set_type* s = sets; s != nullptr; s = s->_next) {
		s->_lock.lock();
		watch_type* const w = find(*s, fd);
		if (w != nullptr)
			drop(*s, *w);
		s->_lock.unlock();
	}
	sets_lock.unlock();
}

static auto count_edge(set_type& s) noexcept -> void {

	++s._edges;
	ca::sys::impl::changed.store<ca::memory_order::release>(&unmute);
}


// -- CONTROL ----------------------------------------------------------------

[[nodiscard]] static auto check(const int fd) noexcept -> ca::result<ca::u64> {

	if (ca::sys::impl::is_socket(fd)) {
		const auto* const known = ca::sys::impl::operations_of(fd);
		return known != nullptr ? known->_base(fd) : ca::result<ca::u64>{failed(ca::errc::bad_descriptor)};
	}
	if (!ca::sys::impl::is_native(fd)) {
		const auto handle = ca::sys::impl::handle_of(fd);
		if (!handle)
			return handle.propagate();
		return failed(ca::errc::not_permitted);
	}
	const ca::sys::impl::native_object* const object = ca::sys::impl::object_of(fd);
	if (object == nullptr) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	if (object->_operations->_ready == nullptr) [[unlikely]]
		return failed(ca::errc::not_permitted);
	return ca::u64{0U};
}

[[nodiscard]] static auto add(set_type& s, const int fd, const ca::u64 socket, const ca::sys::epoll_event& event) noexcept -> ca::result<void> {

	if (find(s, fd) != nullptr) [[unlikely]]
		return failed(ca::errc::exists);
	const auto block = ca::sys::mallocarray(1U, sizeof(watch_type));
	if (!block) [[unlikely]]
		return block.propagate();
	ca::sys::impl::afd_group* group = nullptr;
	if (ca::sys::impl::is_socket(fd)) {
		const auto joined = join_group(s);
		if (!joined) [[unlikely]] {
			ca::sys::free(*block);
			return joined.propagate();
		}
		group = *joined;
	}
	watch_type& w = *ca::construct_at(static_cast<watch_type*>(*block));
	  w._socket._socket = socket;
	             w._set = &s;
	           w._group = group;
	            w._wait = nullptr;
	            w._data = event.data();
	              w._fd = fd;
	          w._events = event.events();
	           w._muted = 0U;
	       w._in_flight = false;
	          w._queued = false;
	         w._removed = false;
	if (!arm(w)) [[unlikely]] {
		destroy(w);
		return failed(ca::errc::bad_descriptor);
	}
	insert(s, w);
	if ((w._events & ev::edge) != 0U)
		count_edge(s);
	return ca::result<void>{};
}

[[nodiscard]] static auto modify(set_type& s, const int fd, const ca::sys::epoll_event& event) noexcept -> ca::result<void> {

	watch_type* const w = find(s, fd);
	if (w == nullptr) [[unlikely]]
		return failed(ca::errc::no_entry);
	s._edges -= (w->_events & ev::edge) != 0U ? 1U : 0U;
	if ((event.events() & ev::edge) != 0U)
		count_edge(s);
	w->_events = event.events();
	  w->_data = event.data();
	 w->_muted = 0U;
	if (!refresh(*w)) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	return ca::result<void>{};
}

[[nodiscard]] static auto remove(set_type& s, const int fd) noexcept -> ca::result<void> {

	watch_type* const w = find(s, fd);
	if (w == nullptr) [[unlikely]]
		return failed(ca::errc::no_entry);
	drop(s, *w);
	return ca::result<void>{};
}

[[nodiscard]] auto ca::sys::impl::poll_set_control(const int epfd, const int op, const int fd, const ca::sys::epoll_event* const event) noexcept -> ca::result<void> {

	set_type* const s = set_of(epfd);
	if (s == nullptr) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	if (event != nullptr && (event->events() & ~SUPPORTED) != 0U) [[unlikely]]
		return failed(ca::errc::invalid_argument);
	const auto socket = op == ca::sys::impl::epoll_op_add ? check(fd) : ca::result<ca::u64>{0U};
	if (!socket) [[unlikely]]
		return socket.propagate();
	s->_lock.lock();
	const auto done = op == ca::sys::impl::epoll_op_add ? add(*s, fd, *socket, *event)
		: op == ca::sys::impl::epoll_op_modify ? modify(*s, fd, *event)
		: remove(*s, fd);
	s->_lock.unlock();
	return done;
}


// -- WAIT -------------------------------------------------------------------

/* What holds of what w wants, its request being over. */
[[nodiscard]] static auto answer_of(const watch_type& w) noexcept -> ca::u32 {

	const ca::u32 wanted = wanted_of(w);
	if (w._group == nullptr) {
		ca::sys::impl::native_object* const object = ca::sys::impl::object_of(w._fd);
		return object != nullptr ? object->_operations->_ready(*object, wanted) & wanted : FAILURES;
	}
	if (w._status._status < 0 || w._request._count == 0U)
		return 0U;
	return ca::sys::impl::from_afd(w._socket._events) & wanted;
}

/* The end of w's request: fills event and returns true when there is something to tell. */
[[nodiscard]] static auto complete(set_type& s, watch_type& w, ca::sys::epoll_event& event) noexcept -> bool {

	stop_waiting(w);
	w._in_flight = false;
	--s._in_flight;
	if (w._removed) {
		if (!w._queued)
			destroy(w);
		return false;
	}
	const ca::u32 ready = answer_of(w);
	if (ready == 0U) {
		enqueue(w);
		return false;
	}
	event = ca::sys::epoll_event{ready, w._data};
	if ((w._events & ev::oneshot) != 0U)
		w._muted = REPORTED | FAILURES;
	else if ((w._events & ev::edge) != 0U)
		w._muted |= ready;
	enqueue(w);
	return true;
}

/* Asks again about every watch queued; how many could not be, each told as failed. */
[[nodiscard]] static auto arm_queued(set_type& s, const ca::span<ca::sys::epoll_event> reported) noexcept -> ca::usz {

	ca::usz count = 0U;
	watch_type* w = ca::exchange(s._queue, nullptr);
	while (w != nullptr) {
		watch_type* const next = w->_next_queued;
		w->_queued = false;
		if (w->_removed) {
			if (!w->_in_flight)
				destroy(*w);
		}
		else if (!w->_in_flight && !arm(*w)) [[unlikely]] {
			if (count < reported.size())
				reported.data()[count++] = ca::sys::epoll_event{FAILURES, w->_data};
			enqueue(*w);
		}
		w = next;
	}
	return count;
}

/* Rounded up, so a wait never ends early. */
[[nodiscard]] static auto milliseconds_until(const ca::i64 deadline) noexcept -> DWORD {

	const ca::i64 left = deadline - ca::sys::now(ca::sys::clock::monotonic);
	if (left <= 0)
		return 0U;
	const ca::i64 milliseconds = left / 1000000 + (left % 1000000 != 0 ? 1 : 0);
	return milliseconds < 0x7FFFFFFF ? static_cast<DWORD>(milliseconds) : 0x7FFFFFFFU;
}

[[nodiscard]] auto ca::sys::impl::poll_set_wait(const int epfd, const ca::span<ca::sys::epoll_event> reported, const ca::i64 timeout_ns) noexcept -> ca::result<ca::usz> {

	set_type* const s = set_of(epfd);
	if (s == nullptr) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	constexpr ca::i64 never = 0x7FFFFFFFFFFFFFFF;
	const ca::i64 now = timeout_ns > 0 ? ca::sys::now(ca::sys::clock::monotonic) : 0;
	const ca::i64 deadline = timeout_ns > never - now ? never : now + timeout_ns;
	const ULONG most = static_cast<ULONG>(reported.size() < BATCH ? reported.size() : BATCH);
	for (;;) {
		s->_lock.lock();
		ca::usz count = arm_queued(*s, reported);
		s->_lock.unlock();
		if (count != 0U) [[unlikely]]
			return count;
		OVERLAPPED_ENTRY entries[BATCH];
		ULONG got = 0U;
		const DWORD wait = timeout_ns < 0 ? INFINITE : timeout_ns == 0 ? 0U : milliseconds_until(deadline);
		if (::GetQueuedCompletionStatusEx(s->_port, entries, most, &got, wait, FALSE) == 0) {
			if (::GetLastError() != WAIT_TIMEOUT) [[unlikely]]
				return ca::failure{ca::sys::impl::windows_error()};
			if (timeout_ns == 0 || (timeout_ns > 0 && ca::sys::now(ca::sys::clock::monotonic) >= deadline))
				return ca::usz{0U};
			continue;
		}
		s->_lock.lock();
		for (ULONG i = 0U; i < got; ++i) {
			watch_type* const w = reinterpret_cast<watch_type*>(entries[i].lpOverlapped);
			if (complete(*s, *w, reported.data()[count]))
				++count;
		}
		s->_lock.unlock();
		if (count != 0U)
			return count;
	}
}


// -- LIFECYCLE --------------------------------------------------------------

/* Everything still in flight comes back before its memory goes. */
[[nodiscard]] static auto close_set(ca::sys::impl::native_object& object) noexcept -> ca::result<void> {

	set_type& s = reinterpret_cast<set_type&>(object);
	sets_lock.lock();
	set_type** link = &sets;
	while (*link != nullptr && *link != &s)
		link = &(*link)->_next;
	if (*link != nullptr)
		*link = s._next;
	sets_lock.unlock();
	s._lock.lock();
	for (ca::usz i = 0U; i < s._capacity; ++i) {
		while (s._buckets[i] != nullptr)
			drop(s, *s._buckets[i]);
	}
	static_cast<void>(arm_queued(s, {}));
	while (s._in_flight != 0U) {
		DWORD bytes = 0U;
		ULONG_PTR key = 0U;
		OVERLAPPED* done = nullptr;
		ca::sys::epoll_event ignored{};
		::GetQueuedCompletionStatus(s._port, &bytes, &key, &done, INFINITE);
		if (done == nullptr) [[unlikely]]
			break;
		static_cast<void>(complete(s, *reinterpret_cast<watch_type*>(done), ignored));
	}
	s._lock.unlock();
	while (s._groups != nullptr) {
		ca::sys::impl::afd_group* const group = s._groups;
		s._groups = group->_next;
		::CloseHandle(group->_handle);
		ca::sys::free(group);
	}
	::CloseHandle(s._port);
	::CloseHandle(s._never);
	ca::sys::free(s._buckets);
	ca::sys::free(&s);
	return ca::result<void>{};
}

[[nodiscard]] auto ca::sys::impl::poll_set_create(void) noexcept -> ca::result<int> {

	const auto buckets = make_buckets(FIRST_CAPACITY);
	if (!buckets) [[unlikely]]
		return buckets.propagate();
	const auto block = ca::sys::mallocarray(1U, sizeof(set_type));
	const HANDLE port = block ? ::CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0U, 0U) : nullptr;
	const HANDLE never = port != nullptr ? ::CreateEventW(nullptr, TRUE, FALSE, nullptr) : nullptr;
	if (never == nullptr) [[unlikely]] {
		const ca::error error = block ? ca::sys::impl::windows_error() : block.error();
		if (port != nullptr)
			::CloseHandle(port);
		if (block)
			ca::sys::free(*block);
		ca::sys::free(*buckets);
		return ca::failure{error};
	}
	set_type& s = *ca::construct_at(static_cast<set_type*>(*block));
	s._object._operations = &operations;
	              s._port = port;
	             s._never = never;
	           s._buckets = *buckets;
	          s._capacity = FIRST_CAPACITY;
	             s._count = 0U;
	         s._in_flight = 0U;
	             s._edges = 0U;
	             s._queue = nullptr;
	            s._groups = nullptr;
	const auto fd = ca::sys::impl::adopt_object(s._object);
	if (!fd) [[unlikely]] {
		static_cast<void>(close_set(s._object));
		return fd;
	}
	sets_lock.lock();
	s._next = sets;
	   sets = &s;
	sets_lock.unlock();
	ca::sys::impl::closing.store<ca::memory_order::release>(&forget);
	return fd;
}

#endif
