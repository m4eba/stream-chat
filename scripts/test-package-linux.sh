#!/usr/bin/env bash
# Starts the packages of package-linux.sh in a container with another distribution, which
# only has what a desktop always has: an X server, OpenGL and Vulkan drivers, fonts.
# Usage: test-package-linux.sh <directory with the packages> <image, e.g. fedora:latest>
set -euo pipefail

if [[ "${1:-}" != --inside ]]; then
    self=$(readlink -f "$0")
    exec docker run --rm --init -v "$(readlink -f "$1"):/packages:ro" -v "$self:/test.sh:ro" "$2" bash /test.sh --inside
fi

if command -v apt-get >/dev/null; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -q >/dev/null
    apt-get install -qy --no-install-recommends xvfb x11-utils libgl1 libegl1 libopengl0 libgl1-mesa-dri \
        mesa-vulkan-drivers fontconfig fonts-dejavu-core ca-certificates file procps >/dev/null
elif command -v dnf >/dev/null; then
    dnf install -qy xorg-x11-server-Xvfb xwininfo mesa-libGL mesa-libEGL libglvnd-opengl mesa-dri-drivers \
        mesa-vulkan-drivers fontconfig dejavu-sans-fonts ca-certificates file findutils procps-ng >/dev/null
else
    pacman -Syu --noconfirm --needed xorg-server-xvfb xorg-xwininfo mesa libglvnd vulkan-swrast \
        fontconfig ttf-dejavu ca-certificates file procps-ng >/dev/null
fi

useradd -m user 2>/dev/null || true
mkdir /work && cd /work
cp /packages/StreamChat-*.AppImage /packages/StreamChat-*.tar.gz .
chmod +x StreamChat-*.AppImage  # Downloads lose it
tar -xzf StreamChat-*.tar.gz
rm StreamChat-*.tar.gz
chown -R user /work
archive=$(echo /work/StreamChat-*[0-9])

echo "== Libraries"
fallbacks=$(printf '%s:' "$archive"/usr/lib/fallback/*)  # AppRun adds those the system lacks
missing=$(find "$archive" -type f \( -name '*.so*' -o -perm -u+x \) -exec sh -c \
    'file -b "$1" | grep -q ELF && LD_LIBRARY_PATH=$2 ldd "$1" 2>&1 | grep -E "not found" | sed "s|^|$1: |"' \
    sh {} "$fallbacks" \; || true)
if [[ -n "$missing" ]]; then echo "$missing"; exit 1; fi

for server in StreamChatWhisper StreamChatTranslator; do
    LD_LIBRARY_PATH=$fallbacks "$archive/usr/lib/streamchat/$server" --help >/dev/null
done

Xvfb :99 -screen 0 1280x800x24 >/dev/null 2>&1 &
export DISPLAY=:99
sleep 2

start() {  # Must open its window and keep running
    echo "== $1"
    runuser -u user -- env HOME=/home/user APPIMAGE_EXTRACT_AND_RUN=1 "$1" > /tmp/log 2>&1 &
    local window=
    for _ in $(seq 30); do
        sleep 1
        if grep -q '"Stream Chat"' <<<"$(xwininfo -root -tree)"; then window=yes; break; fi
    done
    sleep 5
    if [[ -z "$window" ]] || ! pgrep -x StreamChat >/dev/null; then
        cat /tmp/log
        echo "It didn't start" >&2
        exit 1
    fi
    pkill -x StreamChat
    wait $! || true
}
start "$archive/StreamChat"
start "$(echo /work/StreamChat-*.AppImage)"
echo "Works"
