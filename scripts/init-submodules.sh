#!/usr/bin/env bash
# Checks out the top-level submodules from a local cache, downloading only pins it lacks.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
cache="${SUBMODULE_CACHE:-$HOME/.cache/stream-chat-submodules}"
mkdir -p "$cache"
exec 9>"$cache/lock"; flock 9
git submodule --quiet init

git config -f .gitmodules --get-regexp '^submodule\..*\.path$' | while read -r key path; do
    name="${key#submodule.}"; name="${name%.path}"
    url="$(git config -f .gitmodules "submodule.$name.url")"
    sha="$(git rev-parse "HEAD:$path")"
    repo="$cache/$(basename "$path").git"
    [ -d "$repo" ] || git init -q --bare "$repo"
    git -C "$repo" cat-file -e "$sha^{commit}" 2>/dev/null ||
        git -C "$repo" fetch -q --depth 1 "$url" "$sha:refs/heads/pin-$sha"
    git -c protocol.file.allow=always -c "submodule.$name.url=file://$repo" \
        submodule update --init --depth 1 -- "$path"
    git -C "$path" remote set-url origin "$url"
done
