#!/bin/sh
# Runs a Windows program under Wine in Docker, with its output and exit status:
# what `make test` runs tests with when CXX is a mingw compiler.
#
#   tooling/wine.sh PROGRAM.exe [ARGS...]
#
# The container has no network and sees the repository read-only; it serves
# every call until it ends by itself after an hour (`docker stop ca-lib-wine`
# ends it sooner). The image, ca-lib-wine, is built on first use from
# tooling/wine/Dockerfile.

root=$(cd "$(dirname "$0")/.." && pwd)
name=ca-lib-wine-$(printf '%s' "$root" | cksum | cut -d' ' -f1)
program=$1
shift
case $program in
/*) ;;
*) program=$PWD/$program ;;
esac

start() {
	docker image inspect ca-lib-wine >/dev/null 2>&1 || docker build -q -t ca-lib-wine "$root/tooling/wine" || return 1
	docker run -d --rm --init --network none --name "$name" -v "$root:$root:ro" ca-lib-wine sleep 3600 || return 1
	docker exec "$name" wineboot
}

if ! docker exec "$name" true 2>/dev/null; then
	mkdir -p "$root/build"
	(
		flock 9
		docker exec "$name" true 2>/dev/null || start
	) 9> "$root/build/wine.lock" >/dev/null || exit 125
fi
exec docker exec -i "$name" timeout 60 wine "$program" "$@"
