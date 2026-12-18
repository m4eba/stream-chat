# Stream Chat

Native Twitch and Kick chat client built with Qt 6, with desktop Widgets and
Android QML interfaces. Includes third-party emotes, account management, saved
split layouts, chat logging, and optional desktop video playback.

## Desktop build (Ubuntu 24.04)

```bash
git clone --recurse-submodules git@github.com:m4eba/stream-chat.git
cd stream-chat
sudo apt-get install build-essential cmake ninja-build pkg-config \
  qt6-base-dev qt6-websockets-dev qt6-svg-dev qt6-multimedia-dev \
  libqt6opengl6-dev libqt6sql6-sqlite qt6-image-formats-plugins zlib1g-dev libzstd-dev \
  autoconf automake libtool golang-go curl unzip libc++-dev libc++abi-dev \
  xvfb xauth xdotool libgl1-mesa-dri
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build --parallel 2
./build/StreamChat
```

Desktop requires C++17 and Qt 6.2 or newer; CI tests Ubuntu's Qt 6.4. Multimedia
modules enable video playback. The first build downloads and compiles the pinned
curl-impersonate submodule and its dependencies; allow extra time and disk space.

To reuse a compatible local curl-impersonate build, set both
`CURL_IMPERSONATE_LIBRARY` (the shared library) and
`CURL_IMPERSONATE_INCLUDE_DIR` (the directory containing `curl/curl.h`) when
configuring CMake. A regular system libcurl does not implement impersonation.

## Tests

```bash
ctest --test-dir build --output-on-failure --parallel 2
```

Tests run offscreen, isolate settings/data under the build directory, and create
temporary SQLite databases. Provider tests start local HTTP/WebSocket servers;
no Twitch/Kick credentials, public chat connections, or Docker services are
required. Desktop mouse tests never use the current desktop display. Desktop HTTP tests exercise the real curl backend.

Desktop UI and workflow suites run real application widgets on private Xvfb
displays, with local protocol fixtures and process-restart checks. See
[desktop test details](tests/GUI_TESTS.md). Historical fixture-only tests remain
in other suites; passing those alone does not establish feature coverage. New regressions cover production
persistence, OAuth, provider protocols, layouts, settings, logging, and HTTP;
see [the review notes](doc/code-review.md) for scope and limitations.

For native coverage, configure a separate host GCC build with
`-DENABLE_COVERAGE=ON -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug`, build it, then
run CTest. With `gcovr` installed (Ubuntu: `sudo apt install gcovr`):

```bash
gcovr build-coverage --root . --filter src/ --object-directory build-coverage \
  --merge-mode-functions separate \
  --html-details build-coverage/coverage.html --print-summary
```

Use `build-coverage` as the CMake build directory for this command. CI uploads
native HTML, Cobertura XML, and JSON summaries covering application sources;
untested compiled sources count toward the total. Coverage is off by default.
Function variants compiled for different backends (such as Qt HTTP and curl)
are counted separately.

## Live status

Channel-tab live dots follow the sidebar's status refresh. A split tab shows a
red dot while any of its channels is live, including channels in inactive tabs
and detached chat windows.

## Multiple video players

Click **▶** beside a channel name to open its player. Drag another player's
channel label, a channel tab, or a chat-pane header onto the player's **→** or
**↓** drop zone to add a stream beside or below it. The original channel/player
stays open. The center zone replaces the destination stream. Dropping on the
window border opens a menu; cancelling it leaves both views unchanged.

## API proxy

Set `STREAMCHAT_PROXY_URL` to use a custom API proxy (default:
`http://localhost:8688`). The endpoint is read when requests are made, so local
workflow tests can use an isolated proxy on an allocated port.

The TypeScript proxy handles OAuth and cached platform API requests. Use Node
24 LTS, or Node 22.12+ within the 22.x series (CI uses 24). Configure credentials locally; do not commit them.

```bash
cd api_proxy
npm ci
export TWITCH_CLIENT_ID=your-client-id
export TWITCH_CLIENT_SECRET=your-client-secret
# Optional: KICK_CLIENT_ID and KICK_CLIENT_SECRET
npm run typecheck
npm test
npm run test:coverage
npm run build
npm start
```

Type checking includes test code. Proxy coverage includes all source files and
requires 90% lines/statements, 80% branches, and 85% functions. Tests use local
HTTP requests and synthetic upstream responses; server smoke tests also start a
real proxy process and verify shutdown. No platform credentials are needed to
run the tests.

The default port is 8688. Register Twitch's redirect URI as
`http://localhost:8688/callback` and Kick's as
`http://localhost:8688/kick/callback`. `PORT` changes both redirect URIs.
Both can stay registered that way when the proxy runs on another machine: the
Android app receives the redirect on the phone's own `localhost` and passes it on
to the proxy ([oauth_login.cpp](src/services/oauth_login.cpp)).
OAuth sessions stay in memory; polling consumes a successful token response once.
Restarting the proxy cancels pending login sessions. Cached channel data persists
without OAuth sessions or tokens.

Kick chat uses a separate Pusher WebSocket connection. Set
`STREAMCHAT_KICK_WS_URL` before launching the client to override that endpoint
when Kick rotates its public application key; empty or unset values use the
built-in endpoint.

## Android APK

CI builds an arm64 debug APK using Qt 6.11.3, JDK 17, Android SDK 36, build tools
36.0.0, and NDK r27c (`27.2.12479018`). Qt's matching desktop host kit is also
required. Qt Android modules: Multimedia, WebSockets, ShaderTools, and ImageFormats, plus the
standard Qt Quick modules. Android 9 (API 28) is the minimum for this kit.

Provide matching OpenSSL 3 binaries, for example from
[KDAB/android_openssl](https://github.com/KDAB/android_openssl), pinned in CI.

```bash
export QT_ANDROID=/path/to/Qt/6.11.3/android_arm64_v8a
export QT_HOST_PATH=/path/to/Qt/6.11.3/gcc_64
export ANDROID_SDK_ROOT=/path/to/android/sdk
export ANDROID_NDK_ROOT="$ANDROID_SDK_ROOT/ndk/27.2.12479018"
export ANDROID_OPENSSL_ROOT=/path/to/android_openssl/ssl_3/arm64-v8a
export STREAMCHAT_PROXY_URL=https://your-api-proxy.example
scripts/build-android.sh arm64-v8a Debug
```

`STREAMCHAT_PROXY_URL` is built into the app, because a phone cannot reach the
default `localhost` proxy. Login, token refresh, Twitch emotes and badges need it.

APKs are written below `build-android-arm64-v8a/android-build/`.
`BUILD_DIR` and `CMAKE_BUILD_PARALLEL_LEVEL` can override the output directory and
build concurrency. Release builds are unsigned unless signing is configured
separately. CI never requires signing credentials.

For a host build of the QML client, configure `-DMOBILE_BUILD=ON` with a Qt 6.5+
desktop kit. Its executable is `build-mobile/bin/StreamChat` when using
`-B build-mobile`. Run `ctest --test-dir build-mobile --output-on-failure`
for the startup smoke test and QML split-tree tests. `StreamChat --smoke-test`
loads the interface and exits unsuccessfully for QML loading/binding warnings.

## Continuous integration

[GitHub Actions](.github/workflows/ci.yml) runs on pull requests and pushes to `main`:

- Linux desktop compilation and the C++ test suite, with JUnit results.
- Proxy type checking, tests with coverage, compilation, and dependency audit.
- Android arm64 debug APK compilation and packaging.
- Host QML build, startup smoke test, and split-tree interaction tests.

Builds and test results are attached to workflow runs as downloadable artifacts.
The Linux binary requires compatible system Qt/runtime libraries; it is not a
self-contained AppImage.

## Account sync

The desktop app copies channels, and logins if chosen, to the phone with QR codes:
Settings > Phone on the desktop, Settings > Import from Desktop on the phone. The
data is split over several codes that take turns ([sync_payload.cpp](src/services/sync_payload.cpp)).

The codes are not encrypted. Treat codes with logins like a password. They are valid
for five minutes, and are only on screen while that page is open. Both devices then
use the same refresh token, so a platform that replaces it on every use logs out one
of them. Logging in on the phone avoids that. Android
backup is disabled, and SQLite files are restricted to their owner.

## License

MIT; see [LICENSE](LICENSE). QR codes are made with Project Nayuki's
[QR Code generator](https://www.nayuki.io/page/qr-code-generator-library), also MIT
([deps/qrcodegen](deps/qrcodegen)).

The `STREAMCHAT_TWITCH_IRC_URL` environment variable selects a custom Twitch IRC
WebSocket endpoint for local protocol fixtures; it is read when a provider is
created. Without it, the standard Twitch endpoint is used.
