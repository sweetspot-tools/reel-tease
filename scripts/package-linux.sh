#!/bin/sh
# Packages a built Reel Tease for Linux as reel-tease-<version>-linux-standalone.zip (the name the Sweetspot Center
# expects), holding one folder with the binary, the licence, the third-party notices and the docs, plus a checksum.
# Usage: scripts/package-linux.sh <build-dir> [output-dir]
# The build must be a Release build: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
# Only a Linux x86-64 build has been packaged with this script. Windows and macOS packaging are not done (see README).
set -eu

build="${1:?usage: $0 <build-dir> [output-dir]}"
out="${2:-.}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
root="$(cd "$(dirname "$0")/.." && pwd)"

binary="$(find "$build" -type f -name "Reel Tease" -perm -u+x | head -n 1)"
[ -n "$binary" ] || { echo "no ReelTease binary under $build: build it first" >&2; exit 1; }

version="$(sed -n 's/^project(ReelTease VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")"
if tag="$(git -C "$root" describe --tags --abbrev=0 2>/dev/null)"; then version="${tag#v}"; fi

name="reel-tease-${version}-linux-$(uname -m)"
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/$name"

cp "$binary" "$stage/$name/Reel Tease"
cp "$root/LICENSE" "$root/THIRD_PARTY.md" "$root/README.md" "$stage/$name/"
cp -r "$root/LICENSES" "$stage/$name/LICENSES"
mkdir -p "$stage/$name/docs"
cp "$root/docs/calibration-validation.md" "$root/docs/prepare-for-tape-validation.md" "$root/docs/tape-counter-validation.md" "$stage/$name/docs/"

asset="reel-tease-${version}-linux-standalone.zip"
( cd "$stage" && zip -qr "$out/$asset" "$name" )
( cd "$out" && sha256sum "$asset" > "$asset.sha256" )
echo "$out/$asset"
