#!/usr/bin/env bash
# Makes the portable zip and the installer, StreamChat-<version>-windows-x64.zip and
# -setup.exe, in <build dir>/package from a build. Run it in the MSYS2 UCRT64 shell:
# scripts/package-windows.sh [build dir]
# The build dir is relative to the repository, e.g. a Release build with local models
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
build="${1:-build}"
version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"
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

# Licenses of the MSYS2 packages with these libraries, and of our submodules. Some are
# under the GPL, so say exactly which versions they are
licenses="$dir/licenses"
mkdir -p "$licenses"
cp LICENSE "$dir/LICENSE.txt"
for library in curl-impersonate llama.cpp parakeet.cpp whisper.cpp; do
    install -D "deps/$library/LICENSE" "$licenses/$library/LICENSE"
done
packages="$(find "$dir" -name '*.dll' -printf '%P\n' | while read -r file; do
    for original in "/ucrt64/bin/$file" "/ucrt64/share/qt6/plugins/$file"; do
        if [[ -e "$original" ]]; then pacman -Qqo "$original"; fi
    done
done | sort -u)"
[[ -n "$packages" ]]
pacman -Qlq $packages | sed -n 's|^/ucrt64/share/licenses/\(.*[^/]\)$|\1|p' |
    while read -r file; do install -D "/ucrt64/share/licenses/$file" "$licenses/$file"; done
{
    echo "StreamChat itself is under the MIT license, see LICENSE.txt. The libraries in this"
    echo "package have their own licenses, see the folders next to this file. Some are under the"
    echo "GPL, so the package as a whole is too."
    echo
    echo "Source of StreamChat: https://github.com/m4eba/stream-chat, commit $(git rev-parse HEAD)"
    echo "Libraries from MSYS2, whose pages link to their sources:"
    echo
    pacman -Q $packages | sed 's|\(.*\) \(.*\)|https://packages.msys2.org/packages/\1 \2|'
} > "$licenses/SOURCES.txt"

name="StreamChat-$version-windows-x64"
(cd "$package" && cmake -E tar cf "$name.zip" --format=zip StreamChat)
makensis -V2 "-DVERSION=$version" "-DSOURCE=$(cygpath -aw "$dir")" \
    "-DOUTPUT=$(cygpath -aw "$package/$name-setup.exe")" packaging/windows/installer.nsi
ls -l "$package/$name"*
