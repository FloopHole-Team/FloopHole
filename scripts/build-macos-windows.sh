#!/bin/sh
set -eu

if [ "$(uname -s)" != Darwin ]; then
    printf '%s\n' 'Building both versions requires a Mac with Xcode Command Line Tools.' >&2
    exit 1
fi

if ! command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
    printf '%s\n' 'Install MinGW-w64 first: brew install mingw-w64' >&2
    exit 1
fi

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="$repo_root/build-win64"
. "$repo_root/scripts/package-release.sh"

"$repo_root/scripts/build-macos.sh"
cmake -S "$repo_root" -B "$build_dir" -G "Unix Makefiles" \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    "-DCMAKE_TOOLCHAIN_FILE=$repo_root/cmake/mingw-w64-x86_64.cmake"
cmake --build "$build_dir" --target FloopHole --parallel

printf 'Windows x64 VST3: %s\n' "$build_dir/VST3/FloopHole.vst3"
printf 'Windows x64 standalone ZIP: %s\n' "$build_dir/VST3/FloopHole_x64.zip"
package_release windows-x64 "$build_dir/VST3/FloopHole.vst3"
