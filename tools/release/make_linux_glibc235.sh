#!/usr/bin/env bash
# The Linux archive built on Ubuntu 22.04, so that it runs on glibc 2.35 and newer (the owner's choice,
# 2026-11-12; Q-018). The build runs in a rootless Ubuntu 22.04 root (~/deps/ubuntu-22.04-root, entered by
# ~/deps/ubuntu-22.04-enter.sh: a user namespace, no sudo) with GCC 13 (ppa:ubuntu-toolchain-r/test),
# libstdc++ and libgcc linked statically. CMake is the Android SDK's 4.1.2 (Ubuntu 22.04's 3.22 is older
# than the 3.25 the build asks for).
#
# Usage: tools/release/make_linux_glibc235.sh <out-dir>
#   Configures build-probe/glibc235/tree on its first run, then builds the package target there and puts
#   GalaxyEggbert-<version>-linux-x86_64.tar.gz into <out-dir>, with the newest glibc symbol it needs.
#
# No ccache: the root's ccache (4.5) is far older than the host's shared cache (4.11) and must not write
# into it; the tree is kept, so a release rebuilds only what changed.
set -euo pipefail

if [[ $# -lt 1 ]]; then
    sed -n '2,16p' "$0" >&2
    exit 2
fi
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
out="$(mkdir -p "$1" && cd "$1" && pwd)"
enter="$HOME/deps/ubuntu-22.04-enter.sh"
cmake="$HOME/Android/Sdk/cmake/4.1.2/bin/cmake"
tree="$repo/build-probe/glibc235/tree"
[[ -x "$enter" ]] || { echo "missing $enter (the Ubuntu 22.04 root)" >&2; exit 1; }
[[ -x "$cmake" ]] || { echo "missing $cmake (the Android SDK's CMake 4.1.2)" >&2; exit 1; }
version="$(head -n1 "$repo/VERSION.txt" | tr -d '[:space:]')"

if [[ ! -f "$tree/build.ninja" ]]; then
    "$enter" "$cmake" -S "$repo" -B "$tree" -G Ninja -DCMAKE_MAKE_PROGRAM="$(dirname "$cmake")/ninja" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc-13 -DCMAKE_CXX_COMPILER=g++-13 \
        -DBUILD_TESTING=OFF -DCMAKE_EXE_LINKER_FLAGS='-static-libstdc++ -static-libgcc'
fi
"$enter" "$cmake" --build "$tree" --target GalaxyEggbert --parallel 4
"$enter" "$cmake" --build "$tree" --target package --parallel 4
linux="GalaxyEggbert-$version-linux-x86_64.tar.gz"
mv "$tree/$linux" "$out/$linux"
need="$(objdump -T "$tree/GalaxyEggbert" |
         grep -o 'GLIBC_[0-9.]*' | sed 's/GLIBC_//' | sort -V | tail -n1)"
echo "== $out/$linux: needs glibc $need or newer"
