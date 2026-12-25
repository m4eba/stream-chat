#!/usr/bin/env bash
# Tests a finished package by controlling the app from outside, on an invisible screen
# (see tests/app/README.md).
#   test-app.sh <AppImage or program> [pytest arguments]          without an account
#   test-app.sh --login <AppImage or program> [pytest arguments]  logs in to Twitch and Kick
#   test-app.sh --setup-login                                     opens the browser for --login
set -euo pipefail
cd "$(dirname "$0")/.."

export APP_TEST_BROWSER_PROFILE=${APP_TEST_BROWSER_PROFILE:-$HOME/.local/share/stream-chat-test-browser}
if [[ "${1:-}" == --setup-login ]]; then
    # The same password store as in the test, which has no keyring
    exec google-chrome --user-data-dir="$APP_TEST_BROWSER_PROFILE" --password-store=basic --no-first-run \
        --no-default-browser-check https://www.twitch.tv/login https://id.kick.com/login
fi

tests=tests/app/test_anonymous.py
if [[ "${1:-}" == --login ]]; then tests=tests/app/test_login.py; shift; fi
export APP_TEST_EXECUTABLE=$(readlink -f "$1"); shift
export APP_TEST_RESULTS=${APP_TEST_RESULTS:-$PWD/build-package/app-test-results}
rm -rf "$APP_TEST_RESULTS" && mkdir -p "$APP_TEST_RESULTS"

data=$(mktemp -d /tmp/sc-XXXX)  # Short, because sockets are in it
trap 'rm -rf "$data"' EXIT
mkdir -m 700 "$data/run"
printf 'pcm.!default null\nctl.!default null\n' > "$data/asound.conf"

# Nothing of the user's own desktop
unset SESSION_MANAGER DBUS_SESSION_BUS_ADDRESS WAYLAND_DISPLAY XDG_CURRENT_DESKTOP DESKTOP_SESSION
export XDG_RUNTIME_DIR=$data/run ALSA_CONFIG_PATH=$data/asound.conf LANG=C.UTF-8 PYTHONDONTWRITEBYTECODE=1
xvfb-run -a -s '-screen 0 1600x1000x24' dbus-run-session -- bash -c '
    HOME=$1 xfwm4 --compositor=off >/dev/null 2>&1 &
    sleep 1
    /usr/bin/python3 -m pytest -p no:cacheprovider --basetemp "$1/t" --junitxml "$APP_TEST_RESULTS/results.xml" "${@:2}"
    result=$?
    kill %1
    exit $result' _ "$data" -v "$tests" "$@"
