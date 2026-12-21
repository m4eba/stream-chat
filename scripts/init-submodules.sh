#!/usr/bin/env bash
# Checks out the top-level submodules from a local cache, downloading only pins it lacks.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
cache="${SUBMODULE_CACHE:-$HOME/.cache/stream-chat-submodules}"
mkdir -p "$cache"
# Git Bash on Windows has no flock
if command -v flock >/dev/null; then exec 9>"$cache/lock"; flock 9; fi
git submodule --quiet init

git config -f .gitmodules --get-regexp '^submodule\..*\.path$' | while read -r key path; do
    name="${key#submodule.}"; name="${name%.path}"
    url="$(git config -f .gitmodules "submodule.$name.url")"
    sha="$(git rev-parse "HEAD:$path")"
    repo="$cache/$(basename "$path").git"
    [ -d "$repo" ] || git init -q --bare "$repo"
    git -C "$repo" cat-file -e "$sha^{commit}" 2>/dev/null ||
        git -C "$repo" fetch -q --depth 1 "$url" "$sha:refs/heads/pin-$sha"
    repo="$(git -C "$repo" rev-parse --absolute-git-dir)"  # C:/... on Windows
    git -c protocol.file.allow=always -c core.longpaths=true -c "submodule.$name.url=file:///${repo#/}" \
        submodule update --init --depth 1 -- "$path"
    git -C "$path" remote set-url origin "$url"
    git -C "$path" config core.longpaths true  # Windows: paths in llama.cpp pass MAX_PATH
done
