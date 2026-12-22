#!/bin/sh
set -eu

if [ "$(uname -s)" != Darwin ]; then
    printf '%s\n' 'Building the macOS VST3 requires a Mac with Xcode Command Line Tools.' >&2
    exit 1
fi

if ! command -v cmake >/dev/null 2>&1; then
    printf '%s\n' 'CMake 3.20 or newer is required.' >&2
    exit 1
fi

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="$repo_root/build-macos"
. "$repo_root/scripts/package-release.sh"

cmake -P "$repo_root/scripts/init.cmake"
cmake -S "$repo_root" -B "$build_dir" -G "Unix Makefiles" \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
cmake --build "$build_dir" --target FloopHole --parallel

printf 'macOS VST3: %s\n' "$build_dir/VST3/FloopHole.vst3"
package_release macos-universal "$build_dir/VST3/FloopHole.vst3"
