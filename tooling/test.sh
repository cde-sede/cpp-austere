#!/bin/sh
# Runs one test, tests/NAME.cpp; called by `make test` once per test (in
# parallel under -j), which sets CXX, MODE, CXXFLAGS, LDFLAGS, LIB, BUILD and,
# in `make matrix`, TAG (the configuration, put before each line). Prints one
# line and writes BUILD/tests/NAME.result (pass, fail or skip), which
# tooling/test_summary.sh counts. Exits 0 unless it cannot run at all.
#
#   tooling/test.sh tests/NAME.cpp
#
# The first lines of each test say what must happen:
#
#   // expect: exit N          builds, runs, exits with status N
#   // expect: error REGEX     does not build; diagnostics match REGEX (grep -E)
#   // expect: trap            builds, then dies by a trap (SIGILL or SIGTRAP)
#   // expect: report REGEX    builds, runs, fails, and its stderr matches REGEX (grep -E): what
#                              a sanitizer prints
#   // mode: debug             only checked in debug builds (or: release)
#   // sanitize: NAME...       only checked when SAN (make SAN=...) has every NAME (address,
#                              undefined; coverage: COVERAGE=1); !NAME: only when it has not
#                              (UBSan's checks and coverage counters keep the optimizer from
#                              proving what the compile-time access checks need)
#
# SAN=address and COVERAGE=1 need libc's runtime: freestanding links are skipped, "both"
# links against libc only. Each run of a coverage build writes BUILD/tests/NAME.profraw.
#   // link: freestanding      linked without libc, ca's own _start and runtime (RUNTIME,
#                              built from src/runtime/), no startup files: twice, -static
#                              and -static-pie, both run
#   // link: libc              against libc only (threads, or libc compared on purpose)
#   // link: both              checked twice: against libc, then freestanding; what a test
#                              that runs (exit, trap) does without a link line
#   // ldflags: FLAGS...       added to every link of the test (-Wl,--export-dynamic, ...)
#   // shared: NAME SOURCE [FLAGS...]
#                              before the test, builds tests/SOURCE into BUILD/tests/NAME_libraries/
#                              libNAME.so (-fPIC -shared, no libc, no stack protector, FLAGS
#                              after; {dir} in FLAGS is that directory), in the order of the
#                              lines; the test sees the directory as the string CA_TEST_LIBRARIES
#   // dll: NAME SOURCE [FLAGS...]
#                              the same for a test of Windows only (skipped elsewhere): NAME.dll,
#                              without the C runtime nor an entry point unless FLAGS give them
#   // prebuilt: PATH COMMAND  a test of Windows only that loads a DLL ca does not build, which
#                              COMMAND puts at PATH: skipped without it; the test sees its full
#                              path as the string CA_TEST_PREBUILT
#
# WINDOWS=1 (a mingw CXX): links against the C runtime only, runs the program with RUN, takes exit
# status 29 (STATUS_ILLEGAL_INSTRUCTION, truncated) as a trap, and skips a test, naming what is
# missing, when it needs a system header or a ca function Windows has not, or when
# tooling/windows_skips.txt lists it.
#
# MACOS=1 (a macOS CXX, or a Mac): links against libSystem only, runs the program with RUN, and
# skips a test as WINDOWS=1 does, with tooling/macos_skips.txt. RUN=none (arm64 programs on
# Linux): a test that must run is skipped once it links, and still fails when it does not.

ulimit -c 0
test=$1
name=$(basename "$test" .cpp)
bin=$BUILD/tests/$name
result=$BUILD/tests/$name.result
tag=${TAG:+"[$TAG] "}
mkdir -p "$BUILD/tests"

expect=$(sed -n 's|^// expect: ||p' "$test")
kind=${expect%% *}
arg=${expect#"$kind"}
arg=${arg# }
mode=$(sed -n 's|^// mode: ||p' "$test")

skip() {
	printf '  skip  %s%-36s %s\n' "$tag" "$name" "$1"
	echo skip > "$result"
	exit 0
}

[ -n "$mode" ] && [ "$mode" != "$MODE" ] && skip "$mode builds only"

sanitize=$(sed -n 's|^// sanitize: ||p' "$test")
instrumented=",$SAN,"
[ "$COVERAGE" = 1 ] && instrumented="$instrumented,coverage,"
for term in $sanitize; do
	case $term in
	!*)
		case $instrumented in
		*",${term#!},"*) skip "not with ${term#!}" ;;
		esac ;;
	*)
		case $instrumented in
		*",$term,"*) ;;
		*) skip "SAN=$term only" ;;
		esac ;;
	esac
done

hosted=0
case ",$SAN," in
*,address,*) hosted=1 ;;
esac
[ "$COVERAGE" = 1 ] && hosted=1
export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:allocator_may_return_null=1}"
export LLVM_PROFILE_FILE="$BUILD/tests/$name.profraw"

ldflags=$(sed -n 's|^// ldflags: ||p' "$test")
libraries=$BUILD/tests/${name}_libraries
shared=$(sed -n 's|^// shared: ||p' "$test")
extra=
# Fixtures load through ca::dl, without libc nor a sanitizer runtime: built uninstrumented.
fixture_flags=$(printf '%s\n' $CXXFLAGS | grep -v -e '^-fsanitize' -e '^-fno-sanitize' -e '^-fprofile' -e '^-fcoverage' | tr '\n' ' ')
if [ -n "$shared" ] && [ "$WINDOWS" != 1 ] && [ "$MACOS" != 1 ]; then
	mkdir -p "$libraries"
	extra=-DCA_TEST_LIBRARIES=\"$libraries\"
	while read -r library source flags; do
		flags=$(printf '%s' "$flags" | sed "s|{dir}|$libraries|g")
		# shellcheck disable=SC2086
		if ! out=$($CXX $fixture_flags -fPIC -shared -nostdlib -fno-stack-protector "tests/$source" \
			-o "$libraries/lib$library.so" $flags 2>&1); then
			printf '  FAIL  %s%-36s fixture lib%s.so does not build\n%s\n' "$tag" "$name" "$library" \
				"$(printf '%s\n' "$out" | grep -m3 'error')"
			echo fail > "$result"
			exit 0
		fi
	done <<EOF
$shared
EOF
fi
prebuilt=$(sed -n 's|^// prebuilt: ||p' "$test")
if [ -n "$prebuilt" ]; then
	[ "$WINDOWS" != 1 ] && skip "Windows only"
	[ -f "${prebuilt%% *}" ] || skip "needs ${prebuilt%% *}: run ${prebuilt#* }"
	extra=-DCA_TEST_PREBUILT=\"$PWD/${prebuilt%% *}\"
fi
dlls=$(sed -n 's|^// dll: ||p' "$test")
[ -n "$dlls" ] && [ "$WINDOWS" != 1 ] && skip "Windows only"
if [ -n "$dlls" ]; then
	mkdir -p "$libraries"
	extra=-DCA_TEST_LIBRARIES=\"$PWD/$libraries\"
	while read -r library source flags; do
		flags=$(printf '%s' "$flags" | sed "s|{dir}|$libraries|g")
		case $flags in
		*-lmsvcrt*) ;;
		*) flags="-nostdlib $flags" ;;
		esac
		case $flags in
		*-Wl,-e,* | *-lmsvcrt*) ;;
		*) flags="$flags -Wl,-e,0" ;;
		esac
		# shellcheck disable=SC2086
		if ! out=$($CXX $fixture_flags -shared -static -fno-stack-protector "tests/$source" \
			-o "$libraries/$library.dll" $flags 2>&1); then
			printf '  FAIL  %s%-36s fixture %s.dll does not build\n%s\n' "$tag" "$name" "$library" \
				"$(printf '%s\n' "$out" | grep -m3 'error\|undefined')"
			echo fail > "$result"
			exit 0
		fi
	done <<EOF
$dlls
EOF
fi

# check MODE BIN: builds the test as BIN, against libc (MODE libc) or without it (freestanding),
# runs it, and sets failure (empty when it behaved as expected), out and built.
check() {
	if [ "$1" = freestanding ]; then
		out=$($CXX $CXXFLAGS $extra -c "$test" -o "$2.o" 2>&1) &&
		out=$($CXX "$2.o" -o "$2" -nostdlib -static -Wl,-u,_start $ldflags \
			-Wl,--start-group "$LIB" "$RUNTIME" -Wl,--end-group 2>&1) &&
		out=$($CXX "$2.o" -o "$2_pie" -nostdlib -static-pie -Wl,-u,_start $ldflags \
			-Wl,--start-group "$LIB" "$RUNTIME" -Wl,--end-group 2>&1)
	else
		# Compiled, then linked with LDFLAGS alone: -fsanitize=undefined in CXXFLAGS would link
		# UBSan's runtime, in place of ca's handlers.
		out=$($CXX $CXXFLAGS $extra -c "$test" -o "$2.o" 2>&1) &&
		out=$($CXX "$2.o" -o "$2$exe" "$LIB" $LDFLAGS $ldflags 2>&1)
	fi
	built=$?
	if [ "$WINDOWS" = 1 ] && [ "$kind" != error ] && [ $built -ne 0 ]; then
		absent=$(printf '%s\n' "$out" | sed -n -e "s/.*undefined reference to \`\(ca::[^']*\)'.*/\1/p" \
			-e 's/.*fatal error: \(.*\): No such file.*/<\1>/p' | head -1)
		[ -n "$absent" ] && skip "not on Windows: $absent"
	fi
	if [ "$MACOS" = 1 ] && [ "$kind" != error ] && [ $built -ne 0 ]; then
		absent=$(printf '%s\n' "$out" | sed -n -e 's/.*undefined symbol: \(_*ZNK*2ca.*\)/\1/p' \
			-e 's/.*"\(ca::.*\)", referenced from:.*/\1/p' \
			-e "s/.*fatal error: '\(.*\)' file not found.*/<\1>/p" | head -1 | c++filt -_)
		[ -n "$absent" ] && skip "not on macOS: $absent"
	fi
	[ "$RUN" = none ] && [ "$kind" != error ] && [ $built -eq 0 ] && skip "links, not run"
	failure=
	case $kind in
	error)
		if [ $built -eq 0 ]; then
			failure="built, but must not"
		elif ! printf '%s\n' "$out" | grep -Eq -- "$arg"; then
			failure="rejected, but not with /$arg/"
		fi ;;
	report)
		if [ $built -ne 0 ]; then
			failure="does not build"
		else
			stderr=$($RUN "$2$exe" 2>&1 >/dev/null)
			status=$?
			if [ $status -eq 0 ]; then
				failure="expected a report, exited 0"
			elif ! printf '%s\n' "$stderr" | grep -Eq -- "$arg"; then
				failure="status $status, stderr does not match /$arg/"
			fi
		fi ;;
	exit|trap)
		if [ $built -ne 0 ]; then
			failure="does not build"
		else
			status=$($RUN "$2$exe" >/dev/null 2>&1; echo $?)
			if [ "$1" = freestanding ] && [ "$status" = "$arg" ]; then
				pie=$("$2_pie" >/dev/null 2>&1; echo $?)
				[ "$pie" != "$status" ] && status="$pie (static-pie)"
			fi
			if [ "$kind" = exit ] && [ "$status" != "$arg" ]; then
				failure="expected exit $arg, got status $status"
			elif [ "$kind" = trap ] && [ "$status" != 132 ] && [ "$status" != 133 ] \
				&& { [ "$WINDOWS" != 1 ] || [ "$status" != 29 ]; }; then
				failure="expected a trap, got status $status"
			fi
		fi ;;
	*)
		failure='no "// expect:" line' ;;
	esac
	[ "$1" = freestanding ] && [ -n "$failure" ] && failure="(freestanding) $failure"
}

link=$(sed -n 's|^// link: ||p' "$test")
[ -z "$link" ] && [ "$kind" != error ] && link=both
[ "$link" = freestanding ] && [ $hosted -eq 1 ] && skip "freestanding, not with SAN=$SAN COVERAGE=$COVERAGE"
[ "$link" = both ] && [ $hosted -eq 1 ] && link=libc
exe=
if [ "$WINDOWS" = 1 ]; then
	reason=$(sed -n "s/^$name //p" tooling/windows_skips.txt)
	[ -n "$reason" ] && skip "not on Windows: $reason"
	[ "$link" = freestanding ] && skip "freestanding, not on Windows"
	[ -n "$shared" ] && skip "ELF fixtures, not on Windows"
	[ "$link" = both ] && link=libc
	exe=.exe
fi
if [ "$MACOS" = 1 ]; then
	reason=$(sed -n "s/^$name //p" tooling/macos_skips.txt)
	case $reason in
	"darling: "*)
		case $RUN in
		*darling.sh) skip "not under Darling: ${reason#darling: }" ;;
		esac ;;
	"arm64: "*)
		case $CXX-$(uname -sm) in
		*aarch64-macos* | *"Darwin arm64") skip "not on arm64: ${reason#arm64: }" ;;
		esac ;;
	?*) skip "not on macOS: $reason" ;;
	esac
	[ "$link" = freestanding ] && skip "freestanding, not on macOS"
	[ -n "$shared" ] && skip "ELF fixtures, not on macOS"
	[ "$link" = both ] && link=libc
fi
case $link in
freestanding)
	check freestanding "$bin" ;;
both)
	check libc "$bin"
	[ -z "$failure" ] && check freestanding "${bin}_freestanding" ;;
*)
	check libc "$bin" ;;
esac

if [ -z "$failure" ]; then
	printf '  ok    %s%s\n' "$tag" "$name"
	echo pass > "$result"
else
	report=$(printf '  FAIL  %s%-36s %s' "$tag" "$name" "$failure")
	[ $built -ne 0 ] && report=$(printf '%s\n%s' "$report" "$(printf '%s\n' "$out" | grep -m3 'error')")
	printf '%s\n' "$report"
	echo fail > "$result"
fi
exit 0
