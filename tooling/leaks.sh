#!/bin/sh
# Checks that ca leaks nothing from libc or std into user code; called by
# `make leaks`, which sets CXX, CXXFLAGS (with -I<lib>) and LIB.
#
#   headers   every header under src/lib, with everything it includes, stays
#             inside src/lib: no system or std header reaches a user. What the
#             compiler injects into every translation unit (gcc's
#             stdc-predef.h) is not ours and is subtracted.
#   symbols   every external symbol LIB defines is mangled inside namespace
#             ca (functions, inline variables, guards, thread-locals), except
#             the C functions ca provides in libc's place (C_SYMBOLS) and the weak UBSan
#             handlers (__ubsan_handle_*, 3-system/sanitizer/ubsan.cpp).
#   helpers   no compiler runtime helper (libgcc's __popcountdi2, __udivti3, ...):
#             programs linked without libc link no libgcc either.
#   layer 1   every object of 1-primitives references only symbols inside ca:
#             the freestanding layer calls nothing from libc (memcpy, ...), not
#             even the C_SYMBOLS it defines itself, which would recurse.

status=0
inside_ca='^_Z(N[rVKRO]*|GVN|ZN[rVKRO]*|THN|TWN|TVN)2ca'
C_SYMBOLS='memcpy memmove memset memcmp bcmp memchr strlen'
flags=$(printf '%s\n' $CXXFLAGS | grep -v -x -e -MMD -e -MP | tr '\n' ' ')

deps() {
	$CXX $flags -x c++ -M "$1" 2>&1 | tr ' \\' '\n\n' | grep -v '^$' | sed 1d | grep -v -x "$1"
}
baseline=$(deps /dev/null)

# names NM_FLAGS FILE: the symbols nm lists, without the underscore Mach-O adds to each.
names() {
	case $CXX-$(uname -s) in
	*macos*) llvm-nm $1 "$2" 2>/dev/null | awk 'NF > 1 { sub(/^_/, "", $NF); print $NF }' ;;
	*Darwin) nm $1 "$2" 2>/dev/null | awk '/^ *[^ ]*:$/ { next } NF { sub(/^_/, "", $NF); print $NF }' ;;
	*) nm $1 "$2" 2>/dev/null | awk 'NF > 1 { print $NF }' ;;
	esac
}

# references FILE: the C_SYMBOLS an ELF object uses, those it defines too.
references() {
	case $CXX-$(uname -s) in
	*macos* | *Darwin) ;;
	*) readelf -rW "$1" | awk '{ print $5 }' | grep -x -F "$(printf '%s\n' $C_SYMBOLS)" ;;
	esac
}

for header in $(find src/lib -name '*.hpp' | sort); do
	outside=$(deps "$header" | grep -v '^src/lib/' | grep -v -x -F "${baseline:-/}")
	if [ -n "$outside" ]; then
		printf '  LEAK  %s includes:\n' "$header"
		printf '%s\n' "$outside" | sed 's/^/          /'
		status=1
	fi
done

symbols=$(names '-g --defined-only' "$LIB" \
	| grep -v -E "$inside_ca" | grep -v -x -F "$(printf '%s\n' $C_SYMBOLS)" | grep -v -E '^__ubsan_handle_[a-z0-9_]+$')
if [ -n "$symbols" ]; then
	printf '  LEAK  %s defines symbols outside ca:\n' "$LIB"
	printf '%s\n' "$symbols" | sed 's/^/          /'
	status=1
fi

helpers=$(names -u "$LIB" | grep -E '^__[a-z0-9]+[dt]i[0-9]$|^__(u)?(div|mod)ti3$|^__cpu_(model|indicator)' | sort -u)
if [ -n "$helpers" ]; then
	printf '  LEAK  %s references compiler runtime (libgcc) helpers, absent without it:\n' "$LIB"
	printf '%s\n' "$helpers" | sed 's/^/          /'
	status=1
fi

for object in $(find "$(dirname "$LIB")/src/lib/1-primitives" -name '*.o' 2>/dev/null | sort); do
	outside=$( (names -u "$object"; references "$object") | grep -v -E "$inside_ca" | sort -u)
	if [ -n "$outside" ]; then
		printf '  LEAK  %s (layer 1) references symbols outside ca:\n' "$object"
		printf '%s\n' "$outside" | sed 's/^/          /'
		status=1
	fi
done

if [ $status -eq 0 ]; then
	echo "leaks: none ($(find src/lib -name '*.hpp' | wc -l) headers, $(names '-g --defined-only' "$LIB" | wc -l) symbols, $CXX)"
fi
exit $status
