#!/usr/bin/env bash
# Makes the portable Windows zip, StreamChat-<version>-windows-x64.zip, from a build.
# Run it in the MSYS2 UCRT64 shell: scripts/package-windows.sh [build dir] [version]
# The build dir is relative to the repository, e.g. a Release build with local models
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
build="${1:-build}"
version="${2:-$(git describe --tags --always --dirty)}"
package="$build/package"
dir="$package/StreamChat"

rm -rf "$package"
cmake --install "$build" --prefix "$dir" --strip

# Qt's libraries and plugins, and the libraries from MSYS2 that the programs load.
# The Vulkan loader too: mpv can't start without it
windeployqt6 --no-translations --no-compiler-runtime --no-system-d3d-compiler --no-opengl-sw "$dir"/*.exe

# What windeployqt leaves out: the libraries of the plugins and the MinGW runtime
find "$dir" -name '*.exe' -o -name '*.dll' | while read -r file; do ldd "$file"; done |
    awk '$3 ~ "^/ucrt64/" { print $3 }' | sort -u | xargs -r cp -t "$dir"

cp LICENSE "$dir/LICENSE.txt"
(cd "$package" && cmake -E tar cf "StreamChat-$version-windows-x64.zip" --format=zip StreamChat)
echo "$package/StreamChat-$version-windows-x64.zip"
