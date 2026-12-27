#!/usr/bin/env bash
# Builds StreamChat-<version>-x86_64.AppImage and .tar.gz in build-package/ (see README.md).
# Arguments are passed to CMake, e.g. -DSTREAMCHAT_DEFAULT_PROXY_URL=https://proxy.example.com
set -euo pipefail
cd "$(dirname "$0")/.."

# The packages need at least the glibc they are built with, and take their libraries from
# Ubuntu, whose licenses are collected with dpkg
. /etc/os-release
if [[ "$ID $VERSION_ID $(uname -m)" != "ubuntu 24.04 x86_64" ]]; then
    echo "Needs Ubuntu 24.04 on x86_64, for example in a container" >&2
    exit 1
fi

out=$PWD/build-package
build=$out/build
appdir=$out/AppDir
tools=${XDG_CACHE_HOME:-$HOME/.cache}/stream-chat-packaging
app_id=io.github.m4eba.StreamChat
plugins=$(qmake6 -query QT_INSTALL_PLUGINS)
export APPIMAGE_EXTRACT_AND_RUN=1  # The tools are AppImages; containers have no FUSE

fetch() {  # url sha256
    local file=$tools/${1##*/}
    if ! sha256sum --status -c <<<"$2  $file" 2>/dev/null; then
        curl -fsSL --retry 3 -o "$file" "$1"
        sha256sum --quiet -c <<<"$2  $file"
    fi
    chmod +x "$file"
}
mkdir -p "$tools"
github=https://github.com
fetch $github/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage \
    c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d
fetch $github/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage \
    ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
fetch $github/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
    2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_TESTING=OFF "$@"
cmake --build "$build" --parallel "$(nproc)"
for feature in HAVE_MULTIMEDIA HAVE_VULKAN; do
    grep -q -- "-D$feature" "$build/build.ninja" || { echo "Built without $feature" >&2; exit 1; }
done
version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")

rm -rf "$appdir"
DESTDIR=$appdir cmake --install "$build" --strip

# What Qt loads at runtime. xcb also runs on Wayland, through XWayland
arguments=()
for plugin in platforms/libqxcb.so platforms/libqoffscreen.so xcbglintegrations/libqxcb-{egl,glx}-integration.so \
    platforminputcontexts/lib{compose,ibus}platforminputcontextplugin.so sqldrivers/libqsqlite.so \
    tls/libqopensslbackend.so iconengines/libqsvgicon.so imageformats/libq{gif,ico,jpeg,svg,webp}.so; do
    install -D -t "$appdir/usr/plugins/${plugin%/*}" "$plugins/$plugin"
done
for directory in "$appdir"/usr/plugins/*/ "$appdir/usr/lib/streamchat"; do
    arguments+=(--deploy-deps-only "$directory")
done
# linuxdeploy leaves most of these out, but not every system has them. See AppRun
fallbacks=(lib{va,va-drm,va-x11,va-wayland}.so.2 lib{asound,com_err}.so.2 libpipewire-0.3.so.0
    lib{jack,gpg-error,harfbuzz,fribidi,usb-1.0,wayland-client,xcb-dri3}.so.0
    lib{expat,fontconfig,uuid,X11-xcb}.so.1 lib{freetype,ICE,SM}.so.6 libgmp.so.10)
for library in "${fallbacks[@]}"; do
    arguments+=(--library "/usr/lib/x86_64-linux-gnu/$library")
done
printf '[Paths]\nPrefix = ..\nPlugins = plugins\n' > "$appdir/usr/bin/qt.conf"
"$tools/linuxdeploy-x86_64.AppImage" --appdir "$appdir" --custom-apprun packaging/linux/AppRun \
    --executable "$appdir/usr/bin/StreamChat" \
    --desktop-file "$appdir/usr/share/applications/$app_id.desktop" \
    --icon-file "$appdir/usr/share/icons/hicolor/512x512/apps/$app_id.png" "${arguments[@]}"
(cd "$out" && "$tools/linuxdeploy-x86_64.AppImage" --appimage-extract usr/bin/patchelf >/dev/null)
for library in "${fallbacks[@]}"; do
    install -D -t "$appdir/usr/lib/fallback/$library" "$appdir/usr/lib/$library"
    rm "$appdir/usr/lib/$library"
    "$out/squashfs-root/usr/bin/patchelf" --set-rpath '$ORIGIN/../..' "$appdir/usr/lib/fallback/$library/$library"
done
# linuxdeploy copied the libraries of the servers, which have them in their own directory
for library in "$appdir"/usr/lib/streamchat/*.so*; do rm -f "$appdir/usr/lib/${library##*/}"; done

# Licenses: linuxdeploy adds those of Ubuntu's libraries, the others are in our submodules.
# Some of Ubuntu's are under the GPL, so say exactly which sources they were built from
docs=$appdir/usr/share/doc
mkdir -p "$docs/streamchat"
cp LICENSE "$docs/streamchat/"
for library in curl-impersonate llama.cpp parakeet.cpp whisper.cpp; do
    cp "deps/$library/LICENSE" "$docs/streamchat/LICENSE.$library"
done
{
    echo "StreamChat itself is under the MIT license, see LICENSE. The libraries in this package"
    echo "have their own licenses, see the directories next to this one. Some are under the GPL,"
    echo "so the package as a whole is too."
    echo
    echo "Source of StreamChat: https://github.com/m4eba/stream-chat, commit $(git rev-parse HEAD)"
    echo "Sources of the libraries from Ubuntu 24.04:"
    echo
    (cd "$docs" && printf '%s\n' */copyright) | sed 's|/copyright||' |
        xargs dpkg-query -W -f '${source:Package} ${source:Version}\n' | sort -u |
        sed 's|\(.*\) \(.*\)|https://launchpad.net/ubuntu/+source/\1/\2|'
} > "$docs/streamchat/SOURCES"

cd "$out"
name=StreamChat-$version
rm -f StreamChat-*.AppImage StreamChat-*.tar.gz
"$tools/appimagetool-x86_64.AppImage" --runtime-file "$tools/runtime-x86_64" --no-appstream \
    "$appdir" "$name-x86_64.AppImage"
tar -czf "$name-x86_64.tar.gz" --owner=0 --group=0 --transform "s|^AppDir|$name|;s|^$name/AppRun$|$name/StreamChat|" \
    --exclude AppDir/.DirIcon --exclude "AppDir/$app_id.*" AppDir
ls -l "$name"-x86_64.*
