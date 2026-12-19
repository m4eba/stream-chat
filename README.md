# Stream Chat

Native Twitch and Kick chat client built with Qt 6. Includes third-party emotes,
account management, saved split layouts, chat logging, and optional video playback
with live captions, translation, and VODs with their chat.

With logging enabled in the settings, a chat starts with its last 100 messages from
the log. The raw log brings back emotes, badges, and colors; the plain chat log only
times, names, and text.

## Desktop build (Ubuntu 24.04)

```bash
git clone --recurse-submodules git@github.com:m4eba/stream-chat.git
cd stream-chat
sudo apt-get install build-essential cmake ninja-build pkg-config \
  qt6-base-dev qt6-websockets-dev qt6-svg-dev libqt6opengl6-dev \
  libmpv-dev libavformat-dev libavcodec-dev libswresample-dev libqt6sql6-sqlite qt6-image-formats-plugins zlib1g-dev libzstd-dev \
  autoconf automake libtool golang-go curl unzip libc++-dev libc++abi-dev \
  glslc libvulkan-dev spirv-headers xvfb xauth xdotool libgl1-mesa-dri
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build --parallel 2
./build/StreamChat
```

Desktop requires C++17 and Qt 6.2 or newer; CI tests Ubuntu's Qt 6.4. libmpv and
the FFmpeg libraries enable video playback; Ubuntu's builds of them are under the
GPL, which matters if you pass on packages that include them. The first build downloads and compiles the pinned
curl-impersonate submodule and its dependencies; allow extra time and disk space.

To reuse a compatible local curl-impersonate build, set both
`CURL_IMPERSONATE_LIBRARY` (the shared library) and
`CURL_IMPERSONATE_INCLUDE_DIR` (the directory containing `curl/curl.h`) when
configuring CMake. A regular system libcurl does not implement impersonation.

The speech recognition server is built from the whisper.cpp submodule into
`build/whisper`, for the CPU and, with `glslc libvulkan-dev spirv-headers`
installed, for every GPU with a Vulkan driver. In existing clones run
`git submodule update --init` first. CMake options: `ENABLE_WHISPER=OFF` leaves it
out, `WHISPER_JOBS` limits its parallel build, and `WHISPER_CMAKE_ARGS` is passed
to whisper.cpp (e.g. `-DGGML_CUDA=ON`).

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
Each chat pane's header shows its own channel's dot and viewer count; both can be
turned off under **Settings → Appearance → Chat Header**. Hover a live
channel in the sidebar to see its thumbnail, title, and category.

## Tabs and split views

Drop a channel, tab or chat-pane header onto a chat to split that chat. Dropping
it along the outer edge of a split view places it next to all chats, over the
full width or height.

A tab's name turns lighter when a chat in it has new messages and orange when
someone mentions or replies to one of your accounts, until you open the tab. The
line below the name has the color of the account in use; in a tab with several
chats, each channel name has its own line.

The arrow above the sidebar makes it smaller: first a strip of channel pictures,
then hidden, with its buttons at the start of the tab bar. **<** brings it back.

## Accounts and anonymous chats

Right-click a channel in the sidebar and pick **Open chat as** to open it with
another account, or with **Anonymous (read-only)**, which needs no sign-in.

Chats in a tab with several chats show the picture of their account behind the
channel name. **Settings → Appearance → Chat Header** can show it always or never.

## Multiple video players

Click **▶** beside a channel name to open its player, or drag **▶** onto a chat
or player to place the stream there. Drag another player's channel label, a channel tab, or a chat-pane header onto the player's **→** or
**↓** drop zone to add a stream beside or below it. The original channel/player
stays open. The center zone replaces the destination stream. Dropping on the
window border opens a menu; cancelling it leaves both views unchanged.

**Settings → Accounts → Video Player → Buffer** is how many seconds of video the
players keep in reserve. More prevents interruptions and gives captions and
translations more time, less is closer to live. Streams run about 3 to 5 seconds
more than that behind live, depending on the length of their segments.

## Full screen

**F11**, the button at the bottom right of a player in a tab, or a double-click on its
video shows the current tab in full screen, without the sidebar, the tabs and the
headers of its panes. Move the mouse over a pane to see its header. **Esc** goes back.

To watch a VOD or a stream with its chat this way, drag the player onto the chat first.

## VODs

Right-click a channel in the sidebar and pick **Browse VODs** to see the past streams
of a Twitch or Kick channel, in a tab like a chat. The buttons at the top switch
between a grid and rows. Move the mouse over a picture or a timeline to look through
the VOD, and click there to start at that time.

The VOD opens in a player, and its chat in a tab that follows the player: it pauses
and seeks with it. Closing the player keeps the chat. The gear in the chat's header
selects where the messages come from, Twitch or Kick, or the logs that StreamChat
wrote during the stream, and an offset if they come too early or too late.

Captions and translations work as for live streams, but aren't saved for VODs. Twitch
VODs older than the newest 100 need `api_proxy` with the route `/twitch/videos`.

## Captions and translation

The **CC** button of a player shows what is said in the stream: transcribed,
translated, or both. **Settings → Captions & Translation** has the size, the
colors, and what new players show.

Speech is recognized on your computer by [Whisper](https://github.com/ggml-org/whisper.cpp),
without Python. It runs in its own process, `StreamChatWhisper`, which StreamChat
starts with the first captions and stops a minute after the last ones. Download a
model in the settings first; larger ones are more accurate, but need a faster
computer. Without a usable GPU, or if it has too little memory, the CPU is used.
Captions appear when the words are spoken, because the sound is recognized while it
waits in the player's buffer; faint words may still be corrected. Translations need
the finished phrase, so long ones may come late. A larger buffer helps.

The translate button in a chat's header translates that chat; translations appear
below the messages. These services can translate:

| Service | Needs |
| --- | --- |
| ChatGPT | OpenAI API key, in the settings or `OPENAI_API_KEY` |
| Claude | Anthropic API key, in the settings or `ANTHROPIC_API_KEY` |
| Codex | `codex` command line program, signed in |
| Claude Code | `claude` command line program, signed in |

The command line programs use your subscription, but take some seconds longer. What
is translated is sent to the chosen service. Keys are stored unencrypted in
StreamChat's settings file.

**Save captions and translations** writes logs to
`<directory>/<platform>/<channel>/<date>-stream.txt` and `<date>-chat.txt`, for
streams while their captions are on and for chats that are being translated.

`STREAMCHAT_WHISPER_SERVER` selects another speech recognition server; the
protocol is described in `src/whisper/whisper_protocol.h`.

## Emotes

The **Twitch** tab of the emote picker lists every emote your account may use,
grouped by channel, including channels you are subscribed to. Accounts connected
before this was added have to sign in to Twitch once more; the tab then shows a
button for it. Kick's API does not offer this, so Kick only shows global emotes
and those of the open channel.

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
OAuth sessions stay in memory; polling consumes a successful token response once.
Restarting the proxy cancels pending login sessions. Cached channel data persists
without OAuth sessions or tokens.

Kick chat uses a separate Pusher WebSocket connection. Set
`STREAMCHAT_KICK_WS_URL` before launching the client to override that endpoint
when Kick rotates its public application key; empty or unset values use the
built-in endpoint.

## Continuous integration

[GitHub Actions](.github/workflows/ci.yml) runs on pull requests and pushes to `main`:

- Linux desktop compilation and the C++ test suite, with JUnit results.
- Proxy type checking, tests with coverage, compilation, and dependency audit.

Builds and test results are attached to workflow runs as downloadable artifacts.
The Linux binary requires compatible system Qt/runtime libraries; it is not a
self-contained AppImage.

## License

MIT; see [LICENSE](LICENSE).

The `STREAMCHAT_TWITCH_IRC_URL` environment variable selects a custom Twitch IRC
WebSocket endpoint for local protocol fixtures; it is read when a provider is
created. Without it, the standard Twitch endpoint is used.
