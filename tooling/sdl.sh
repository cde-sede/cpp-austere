#!/bin/sh
# Downloads SDL3 for mingw (x86-64) into build/sdl3: SDL3.dll, which tests/dl_foreign_sdl.cpp
# loads and is skipped without. The version and its SHA-256 are fixed here.
#
#   tooling/sdl.sh

set -e
version=3.4.22
sum=ae41d22d9ce52214e9d691415caaa1205d9e3eedd0a903a87b0202dba73975c0

root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

curl -fsSL -o "$work/sdl.tar.gz" \
	"https://github.com/libsdl-org/SDL/releases/download/release-$version/SDL3-devel-$version-mingw.tar.gz"
echo "$sum  $work/sdl.tar.gz" | sha256sum -c --quiet
tar -xzf "$work/sdl.tar.gz" -C "$work" "SDL3-$version/x86_64-w64-mingw32/bin/SDL3.dll"
mkdir -p "$root/build/sdl3"
cp "$work/SDL3-$version/x86_64-w64-mingw32/bin/SDL3.dll" "$root/build/sdl3/SDL3.dll"
