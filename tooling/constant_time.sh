#!/bin/sh
# Checks that the cryptography of ca::tls takes the same time whatever its secrets; called by
# `make constant-time` once per configuration, after it built tests/tls_constant_time.cpp, with
# TAG (the configuration, put before each line).
#
#   tooling/constant_time.sh BUILD/tests/tls_constant_time
#
# The test hides its secrets (tests/tls/hidden.hpp): under Valgrind's memcheck they are undefined
# bytes, followed through every instruction, and a branch or an address that depends on one is an
# error. What is run is the program the compiler made, so this is said of each compiler and each
# mode on its own: a compiler may make a branch of code that has none.
#
#   control   run with an argument, the test branches on a hidden byte: Valgrind must report it,
#             or nothing below means anything.
#   secrets   run without, it must end with no report, and with status 0.
#
# x86-64 only (the requests of tests/tls/hidden.hpp), and where there is a valgrind. Exits 1 when
# something is reported, 2 when it could not check.

bin=$1
tag=${TAG:+"[$TAG] "}
REPORTED=99

if ! command -v valgrind >/dev/null 2>&1; then
	echo "${tag}constant time: no valgrind to check with"
	exit 2
fi
if [ "$(uname -m)" != x86_64 ] || [ ! -x "$bin" ]; then
	echo "${tag}constant time: not checked here ($bin)"
	exit 2
fi

valgrind -q --error-exitcode=$REPORTED "$bin" control >/dev/null 2>&1
if [ $? -ne $REPORTED ]; then
	echo "${tag}constant time: FAIL, a branch on a hidden byte is not reported"
	exit 2
fi

out=$(valgrind -q --error-exitcode=$REPORTED --num-callers=8 "$bin" 2>&1)
status=$?
if [ $status -eq 0 ]; then
	echo "${tag}constant time: no branch and no address depends on a secret"
	exit 0
fi
if [ $status -ne $REPORTED ]; then
	echo "${tag}constant time: FAIL, the test ended with status $status"
	exit 1
fi
count=$(printf '%s\n' "$out" | grep -c -E '== (Conditional jump|Use of uninitialised|Syscall param)')
echo "${tag}constant time: FAIL, $count places depend on a secret; the first:"
printf '%s\n' "$out" | sed 's/^==[0-9]*== //' | awk 'NF == 0 { exit } { print "    " $0 }'
exit 1
