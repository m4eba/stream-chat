# Stream Chat

Native Twitch and Kick chat client built with Qt 6. Includes third-party emotes,
account management, saved split layouts, chat logging, and optional video playback
with live captions, translation, and VODs with their chat.

With logging enabled in the settings, a chat starts with its last 100 messages from
the log. The raw log brings back emotes, badges, and colors; the plain chat log only
times, names, and text.

## Install

[Releases](https://github.com/m4eba/stream-chat/releases) have packages for x86-64 computers.

### Windows 10 and 11

- `StreamChat-<version>-windows-x64-setup.exe` installs the app for your user, without
  administrator rights. Windows warns about it, because it isn't signed: **More info → Run
  anyway**. Uninstalling keeps your settings, accounts and logs.
- `StreamChat-<version>-windows-x64.zip`: unpack it and start `StreamChat.exe`.

Its libraries have their own licenses, some of them the GPL; the folder `licenses` lists them.

### Linux

Both packages have the same content, for distributions with glibc 2.39 or newer: Ubuntu
24.04, Debian 13, Fedora 40, or Arch.

- `StreamChat-<version>-x86_64.AppImage`: make it executable (`chmod +x`) and start it.
- `StreamChat-<version>-x86_64.tar.gz`: unpack it and start `StreamChat` in its directory.

Only the graphics drivers come from the system. On Wayland they run through XWayland. The
libraries in them have their own licenses, some of them the GPL; `usr/share/doc` in the
package lists them and their sources.

## Desktop build (Ubuntu 24.04)

```bash
git clone --recurse-submodules git@github.com:m4eba/stream-chat.git
cd stream-chat
sudo apt-get install build-essential cmake ninja-build pkg-config \
  qt6-base-dev qt6-websockets-dev qt6-svg-dev libqt6opengl6-dev \
  libmpv-dev libavformat-dev libavcodec-dev libswresample-dev libqt6sql6-sqlite qt6-image-formats-plugins \
  libvulkan-dev xvfb xauth xdotool libgl1-mesa-dri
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
configuring CMake (on Windows also `CURL_IMPERSONATE_IMPLIB`, its import library).
A regular system libcurl does not implement impersonation.

The servers for speech recognition and local translation are built from the
whisper.cpp, parakeet.cpp and llama.cpp submodules into `build/local-models`, for
the CPU and, with `libvulkan-dev` installed, for every GPU with a Vulkan driver. In
existing clones run `scripts/init-submodules.sh` first (see below). This takes about an hour
of CPU time once. CMake options: `ENABLE_LOCAL_MODELS=OFF` leaves out speech
recognition and Hy-MT3, `LOCAL_MODELS_JOBS` limits their parallel build, and
`LOCAL_MODELS_CMAKE_ARGS` is passed to the libraries (e.g. `-DGGML_CUDA=ON`).

### Several worktrees

`scripts/init-submodules.sh` checks out the submodules from a cache in
`~/.cache/stream-chat-submodules`, so only the first worktree downloads them.

With `ccache` installed, CMake uses it for the app and its libraries. Let it share
results between worktrees in different directories:

```bash
ccache --max-size=10G
ccache --set-config=base_dir=$HOME
ccache --set-config=hash_dir=false  # debug info can name another worktree's path
```

### Linux packages

`scripts/package-linux.sh` builds the AppImage and the archive in `build-package`. It needs
Ubuntu 24.04 and the packages above, and downloads the tools for the AppImage. Its arguments
go to CMake. `scripts/test-package-linux.sh build-package fedora:latest` starts both in a
container with another distribution (needs Docker).

`-DSTREAMCHAT_DEFAULT_PROXY_URL=https://...` sets the [API proxy](#api-proxy) the packages use.

## Desktop build (Windows)

With [MSYS2](https://www.msys2.org/), in its UCRT64 shell:

```bash
pacman -S --needed git patch mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,ccache,pkgconf,qt6-base,qt6-websockets,qt6-svg,qt6-imageformats,mpv,ffmpeg,vulkan-headers,vulkan-loader,shaderc}
git clone --recurse-submodules https://github.com/m4eba/stream-chat.git
cd stream-chat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build --parallel 2
./build/StreamChat.exe
```

Outside that shell, put `C:\msys64\ucrt64\bin` in `PATH` first: the Qt, mpv and
FFmpeg libraries are there. The desktop UI and workflow suites need Xvfb and run
only on Linux; the other tests run on Windows too.

### Windows packages

`scripts/package-windows.sh` puts a build into one folder with the Qt, MinGW, mpv and
FFmpeg libraries it uses, and makes the zip and the installer in `build/package` from it;
they run without MSYS2. The servers for local models go next to `StreamChat.exe`, where
Windows finds the same libraries. GPU support needs the Vulkan driver of the graphics
card. The installer needs `pacman -S mingw-w64-ucrt-x86_64-nsis`.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTREAMCHAT_DEFAULT_PROXY_URL=https://sc.m4eba.com
cmake --build build --parallel 4
scripts/package-windows.sh build
```

## Release

Set the version in `CMakeLists.txt` and push it as a tag, for example `v1.0.0`. GitHub
Actions then builds and tests the Linux and Windows packages, with `https://sc.m4eba.com`
as their proxy, and adds them to a draft release. Publish it by hand.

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
persistence, OAuth, provider protocols, layouts, settings, logging, and HTTP.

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

## Filter open chats

Click a name in front of a message, or a highlighted `@mention`, to open a floating filter
with that user's messages. It starts with the messages still in memory and adds new ones as
they come in. Change the filter in its text field, for example remove `in:` to cover all open
chats. Click a message to jump to it in its chat.

**Open as tab** or **Open as window** keeps the filter; the next name you click then opens a
new one. **Ctrl+Shift+F** or the funnel above the channel list opens a filter tab for all open
chats. A filter tab works like a chat tab: drag it into a split or to another window, and it is
still there after a restart. It then starts with the messages its chats restored from the log.

It takes words and `from:`, `mentions:` and `in:` like the search below, and suggests the
names of users who wrote recently. **Search logs** searches the saved chat for the same.

## Find in a view

**Ctrl+F** opens a small find bar over the chat, search or filter you are in. It finds text and
names in the messages loaded there; older chat needs the search below. **Enter** or **Up** goes
to the next older match, **Shift+Enter** or **Down** to the next newer one, **Esc** closes it.

## Search saved chat

With chat logging on (**Settings**), press **Ctrl+Shift+S** or the magnifier above the
channel list to search the log files. A search is a tab like a chat: drag it into a split
or to another window, and it is still there after a restart.

Messages need every word you type, in any order; put a phrase in `"quotes"`. Click the
search bar to pick a modifier, or type it:

| Modifier | Finds |
| --- | --- |
| `from:anna` | messages anna wrote; `from:*ann*` for every name containing "ann" |
| `mentions:anna` | messages with @anna |
| `in:alpha` | messages in this channel; `in:kick/alpha` if both platforms have one |
| `type:speech` | only what was said in the stream; `type:chat` for only the chat |
| `during:2026-03` | messages of a day, month or year, `today`, `yesterday`, or the last `24h` or `7d` |
| `after:2026-03-01` | messages from this day on |
| `before:2026-03-01` | messages from earlier days |

Use `from:`, `mentions:` or `in:` several times to search for any of them.

Messages from the raw log look like they did in chat. The plain text log has no colors,
badges or emotes, so its messages get a fixed color per name and plain text. Twitch
messages you send from this app are only in the plain text log.

The search also covers saved captions (**Save captions and their translations** in the settings)
and translated chat. Speech has a microphone instead of a name, so `from:` and `mentions:` leave it
out. A translation is shown below its original, and either of them can have the words you type.

### Messages around a result

Point at a message in a search or filter and click the arrows on its right to show the 10
messages before and after it, dimmed and in place, and what was said in the stream at that time. Click the arrows on one of those to load more
from there, or on the message itself to hide them again. They come from the saved logs, so this
needs chat logging, also in a filter.

## Multiple video players

Click **▶** beside a channel name to open its player, or drag **▶** onto a chat
or player to place the stream there. Drag another player's channel label, a channel tab, or a chat-pane header onto the player's **→** or
**↓** drop zone to add a stream beside or below it. The original channel/player
stays open. The center zone replaces the destination stream. Dropping on the
window border opens a menu; cancelling it leaves both views unchanged.

Drop a tab of the main window, a pane or a player outside all windows of the app to open it in
a window of its own. Players go on there without loading again.

**Settings → Accounts → Video Player → Buffer** is how many seconds of video the
players keep in reserve. More prevents interruptions and gives captions and
translations more time, less is closer to live. Streams run about 3 to 5 seconds
more than that behind live, depending on the length of their segments.

## Full screen

**F11**, the button at the bottom right of every player, or a double-click on its video
switches to full screen. A player in its own window then fills the screen. In a tab, all
panes of the tab stay, without the sidebar, the tabs and the headers of the panes. Move the mouse over a pane to see its header. Searches, filters and
lists of VODs always show theirs. **Esc** goes back.

To watch a VOD or a stream with its chat this way, drag the player onto the chat first.

## Player settings

The gear at the bottom right of a player selects the quality, and for VODs the speed, from
0.5× to 4×. The speed stays with the VOD until its player and its chat are closed. Small
players show the volume slider only while the mouse is at the speaker, and the smallest
ones have the captions and the chat of a VOD in the gear's menu.

The gear also links a player with others: unmuting one of the linked players with its red
button mutes the rest. The button at the top of a pane moves its player into a window of
its own.

## VODs

Right-click a channel in the sidebar and pick **Browse VODs** to see the past streams
of a Twitch or Kick channel, in a tab like a chat. The buttons at the top switch
between a grid and rows. Move the mouse over a picture or a timeline to look through
the VOD, and click there to start at that time.

The VOD opens in a player, and its chat in a tab that follows the player: it pauses
and seeks with it. Closing the player keeps the chat. The gear in the chat's header
selects where the messages come from, Twitch or Kick, or the logs that StreamChat
wrote during the stream, and an offset if they come too early or too late.

The chat button at the bottom right of the player opens the chat again if you closed it,
and otherwise brings it to the front. If the player is in a tab, its chat comes to that
tab, because players stop while you look at another one.

Captions and translations work as for live streams, but aren't saved for VODs. Twitch
VODs older than the newest 100 need `api_proxy` with the route `/twitch/videos`.

## Captions and translation

The **CC** button of a player shows what is said in the stream: transcribed,
translated, or both. **Settings → Captions & Translation** has the size, the
colors, the opacity of the background, what new players show, and how long captions
stay after they were spoken.

Speech is recognized on your computer, without Python, in a process of its own:
`StreamChatWhisper`, which StreamChat starts with the first captions and stops a
minute after the last ones. Download a model in the settings first:

- [Whisper](https://github.com/ggml-org/whisper.cpp) in several sizes. Larger ones
  are more accurate, but need a faster computer. **Recognize** decides whether it
  already recognizes unfinished phrases, or waits for the pause after them, which
  needs less computing power.
- [Nemotron Streaming](https://huggingface.co/nvidia/nemotron-3.5-asr-streaming-0.6b)
  recognizes every word as it is spoken and doesn't change it later.

Whisper only gets what sounds like speech, which saves computing power and keeps it from
making up text in silence and music. In noisy places, most speech isn't detected that way.
**Speech Detection** is **Automatic** by default: if no speech is detected for a while, Whisper
tries short pieces of the sound, and once it understands some of them, everything that isn't silent is
recognized. That takes up to a minute, but StreamChat remembers it for the channel. The text
then comes after each phrase, not while somebody speaks, and has more mistakes. Clear singing
is taken for speech as well. **On** and **Off** don't change by themselves.

A player's gear and **CC** menus choose another speech detection for its channel, and up to
three **spoken** languages. Whisper recognizes each phrase in all of them and keeps the best
text, which works better than detecting any language, but takes longer. Whisper Medium tells
Japanese and English apart better than Whisper Large Turbo.

Without a usable GPU, or if it has too little memory, the CPU is used. Captions
appear when the words are spoken, because the sound is recognized while it waits in
the player's buffer. Until a phrase is finished its words may still be corrected,
most of all the faint ones. Translations need a finished sentence, so long ones may
come late. A larger buffer helps.

**Give each speaker a color** tells up to eight voices apart with
[Nemotron Diarization](https://huggingface.co/nvidia/Nemotron-3-Diarization), a 109 MB
download that needs a GPU. Transcribed and translated text of a
speaker have the same color; the first speaker's is the one set for transcribed text.
It works best with few people who take turns; those who shout or talk at the same time
get mixed up. Captions that are turned on again start again with the first speaker.

The translate button in a chat's header translates that chat; translations appear
below the messages. These services can translate:

| Service | Needs |
| --- | --- |
| ChatGPT | OpenAI API key, in the settings or `OPENAI_API_KEY` |
| Claude | Anthropic API key, in the settings or `ANTHROPIC_API_KEY` |
| Codex | `codex` command line program, signed in |
| Claude Code | `claude` command line program, signed in |
| Hy-MT3 | 1.3 GB model, downloaded in the settings, and a GPU with 1.5 GB of free memory |
| Whisper | Whisper Medium, Small, Base or Tiny as the speech model |

While something is missing, such as the model, the key or the program, the entries of
the CC menu and the translate button that need it are disabled, and their tooltips say why.

Whisper translates the speech of streams itself, but only to English, and not chats. It
makes more mistakes than the others, and is meant for computers that can't run Hy-MT3.
For the others, the process `StreamChatTranslator` does this, while there is something to translate or
players show translated captions.
The command line programs use your subscription, but take some seconds longer.
The settings ask ChatGPT, Claude and Codex which models they have, and offer the newest
of each kind; others can be typed in. `opus`, `sonnet` and `haiku` of Claude Code
always are the newest ones that the installed version knows.
[Hy-MT3](https://huggingface.co/tencent/Hy-MT3-1.8B-GGUF) runs on your computer. With
less GPU memory a part of it runs on the CPU. It also works without a GPU, but too
slowly for captions. To the other services, what is translated is sent over the
internet. Keys are stored unencrypted in StreamChat's settings file.

The translate button next to the message box translates what you write in that chat, with the
same service. **Enter** replaces your text with the translation, which you can still change, and
**Enter** again sends it. **Esc** or **Ctrl+Z** brings your text back. **Ctrl+Enter** instead of the first **Enter**
sends your text untranslated. The language is the one the streamer has set for the stream; click it to choose another one for the
chat. Emotes, names and links at the start and end of a message stay as they are, and so do commands.

**Model Status** at the end of the same settings opens a tab that shows how speech
detection, speech recognition and translation are doing. For each stream with captions it
tells how much speech the detection hears and whether it is on, which can be changed there
too. For the models, with any of the services, it shows how long texts take, speed and
load, whether captions were there in time, and the memory, CPU time, process ID and
crashes of both processes. Like a chat tab it can be split and moved to other windows, and
it is there again after a restart. CPU time and RAM are only shown on Linux, and Codex
doesn't tell how many tokens it wrote.

**Save captions and their translations** in the settings)
and translated chat. Speech has a microphone instead of a name, so `from:` and `mentions:` leave it
out. A translation is shown below its original, and either of them can have the words you type.

### Messages around a result

Point at a message in a search or filter and click the arrows on its right to show the 10
messages before and after it, dimmed and in place, and what was said in the stream at that time. Click the arrows on one of those to load more
from there, or on the message itself to hide them again. They come from the saved logs, so this
needs chat logging, also in a filter.

## Multiple video players

Click **▶** beside a channel name to open its player, or drag **▶** onto a chat
or player to place the stream there. Drag another player's channel label, a channel tab, or a chat-pane header onto the player's **→** or
**↓** drop zone to add a stream beside or below it. The original channel/player
stays open. The center zone replaces the destination stream. Dropping on the
window border opens a menu; cancelling it leaves both views unchanged.

Drop a tab of the main window, a pane or a player outside all windows of the app to open it in
a window of its own. Players go on there without loading again.

**Settings → Accounts → Video Player → Buffer** is how many seconds of video the
players keep in reserve. More prevents interruptions and gives captions and
translations more time, less is closer to live. Streams run about 3 to 5 seconds
more than that behind live, depending on the length of their segments.

## Full screen

**F11**, the button at the bottom right of every player, or a double-click on its video
switches to full screen. A player in its own window then fills the screen. In a tab, all
panes of the tab stay, without the sidebar, the tabs and the headers of the panes. Move the mouse over a pane to see its header. Searches, filters and
lists of VODs always show theirs. **Esc** goes back.

To watch a VOD or a stream with its chat this way, drag the player onto the chat first.

## Player settings

The gear at the bottom right of a player selects the quality, and for VODs the speed, from
0.5× to 4×. The speed stays with the VOD until its player and its chat are closed. Small
players show the volume slider only while the mouse is at the speaker, and the smallest
ones have the captions and the chat of a VOD in the gear's menu.

The gear also links a player with others: unmuting one of the linked players with its red
button mutes the rest. The button at the top of a pane moves its player into a window of
its own.

## VODs

Right-click a channel in the sidebar and pick **Browse VODs** to see the past streams
of a Twitch or Kick channel, in a tab like a chat. The buttons at the top switch
between a grid and rows. Move the mouse over a picture or a timeline to look through
the VOD, and click there to start at that time.

The VOD opens in a player, and its chat in a tab that follows the player: it pauses
and seeks with it. Closing the player keeps the chat. The gear in the chat's header
selects where the messages come from, Twitch or Kick, or the logs that StreamChat
wrote during the stream, and an offset if they come too early or too late.

The chat button at the bottom right of the player opens the chat again if you closed it,
and otherwise brings it to the front. If the player is in a tab, its chat comes to that
tab, because players stop while you look at another one.

Captions and translations work as for live streams, but aren't saved for VODs. Twitch
VODs older than the newest 100 need `api_proxy` with the route `/twitch/videos`.

## Captions and translation

The **CC** button of a player shows what is said in the stream: transcribed,
translated, or both. **Settings → Captions & Translation** has the size, the
colors, the opacity of the background, what new players show, and how long captions
stay after they were spoken.

Speech is recognized on your computer, without Python, in a process of its own:
`StreamChatWhisper`, which StreamChat starts with the first captions and stops a
minute after the last ones. Download a model in the settings first:

- [Whisper](https://github.com/ggml-org/whisper.cpp) in several sizes. Larger ones
  are more accurate, but need a faster computer. **Recognize** decides whether it
  already recognizes unfinished phrases, or waits for the pause after them, which
  needs less computing power.
- [Nemotron Streaming](https://huggingface.co/nvidia/nemotron-3.5-asr-streaming-0.6b)
  recognizes every word as it is spoken and doesn't change it later.

Whisper only gets what sounds like speech, which saves computing power and keeps it from
making up text in silence and music. In noisy places, most speech isn't detected that way.
**Speech Detection** is **Automatic** by default: if no speech is detected for a while, Whisper
tries short pieces of the sound, and once it understands some of them, everything that isn't silent is
recognized. That takes up to a minute, but StreamChat remembers it for the channel. The text
then comes after each phrase, not while somebody speaks, and has more mistakes. Clear singing
is taken for speech as well. **On** and **Off** don't change by themselves.

A player's gear and **CC** menus choose another speech detection for its channel, and up to
three **spoken** languages. Whisper recognizes each phrase in all of them and keeps the best
text, which works better than detecting any language, but takes longer. Whisper Medium tells
Japanese and English apart better than Whisper Large Turbo.

Without a usable GPU, or if it has too little memory, the CPU is used. Captions
appear when the words are spoken, because the sound is recognized while it waits in
the player's buffer. Until a phrase is finished its words may still be corrected,
most of all the faint ones. Translations need a finished sentence, so long ones may
come late. A larger buffer helps.

**Give each speaker a color** tells up to eight voices apart with
[Nemotron Diarization](https://huggingface.co/nvidia/Nemotron-3-Diarization), a 109 MB
download that needs a GPU. Transcribed and translated text of a
speaker have the same color; the first speaker's is the one set for transcribed text.
It works best with few people who take turns; those who shout or talk at the same time
get mixed up. Captions that are turned on again start again with the first speaker.

The translate button in a chat's header translates that chat; translations appear
below the messages. These services can translate:

| Service | Needs |
| --- | --- |
| ChatGPT | OpenAI API key, in the settings or `OPENAI_API_KEY` |
| Claude | Anthropic API key, in the settings or `ANTHROPIC_API_KEY` |
| Codex | `codex` command line program, signed in |
| Claude Code | `claude` command line program, signed in |
| Hy-MT3 | 1.3 GB model, downloaded in the settings, and a GPU with 1.5 GB of free memory |
| Whisper | Whisper Medium, Small, Base or Tiny as the speech model |

While something is missing, such as the model, the key or the program, the entries of
the CC menu and the translate button that need it are disabled, and their tooltips say why.

Whisper translates the speech of streams itself, but only to English, and not chats. It
makes more mistakes than the others, and is meant for computers that can't run Hy-MT3.
For the others, the process `StreamChatTranslator` does this, while there is something to translate or
players show translated captions.
The command line programs use your subscription, but take some seconds longer.
The settings ask ChatGPT, Claude and Codex which models they have, and offer the newest
of each kind; others can be typed in. `opus`, `sonnet` and `haiku` of Claude Code
always are the newest ones that the installed version knows.
[Hy-MT3](https://huggingface.co/tencent/Hy-MT3-1.8B-GGUF) runs on your computer. With
less GPU memory a part of it runs on the CPU. It also works without a GPU, but too
slowly for captions. To the other services, what is translated is sent over the
internet. Keys are stored unencrypted in StreamChat's settings file.

The translate button next to the message box translates what you write in that chat, with the
same service. **Enter** replaces your text with the translation, which you can still change, and
**Enter** again sends it. **Esc** or **Ctrl+Z** brings your text back. **Ctrl+Enter** instead of the first **Enter**
sends your text untranslated. The language is the one the streamer has set for the stream; click it to choose another one for the
chat. Emotes, names and links at the start and end of a message stay as they are, and so do commands.

**Model Status** at the end of the same settings opens a tab that shows how speech
detection, speech recognition and translation are doing. For each stream with captions it
tells how much speech the detection hears and whether it is on, which can be changed there
too. For the models, with any of the services, it shows how long texts take, speed and load, whether captions were there in time, and the memory, CPU time, process
ID and crashes of both processes. Like a chat tab it can be split and moved to other
windows, and it is there again after a restart. CPU time and RAM are only shown on
Linux, and Codex doesn't tell how many tokens it wrote.

**Save captions and their translations** writes `<date>-stream.txt` and, for example,
`<date>-stream-german.txt` to `<directory>/<platform>/<channel>/` while the captions of
a stream are on. With chat logging on, translated chat messages are saved next to the
chat log `<date>.txt` as `<date>-german.txt`. Each language has its own file, and lines
that belong together have the same time. In the files of streams that is the local time
when it was broadcast, in milliseconds, or when it arrived if the stream doesn't tell. Speech that already is in the language you
translate to is in both files. If speakers are told apart, the lines of streams begin with
`Speaker 1:`, `Speaker 2:` and so on.

`STREAMCHAT_WHISPER_SERVER` and `STREAMCHAT_TRANSLATION_SERVER` select other servers
for speech recognition and translation. Their protocols are described in
`src/whisper/whisper_protocol.h` and `src/translation_server/translation_protocol.h`.

To find out why a caption was wrong or late, set `STREAMCHAT_CAPTION_TRACE` to a file. It
gets a line for everything that happens to captions: what was heard, what the translator
was asked and answered, and what was on screen at which position of the video. The
`caption_replay` target (not built by default) plays a sound file to the captions without
a window, to try the same again.

## Emotes

The **Twitch** tab of the emote picker lists every emote your account may use,
grouped by channel, including channels you are subscribed to. Accounts connected
before this was added have to sign in to Twitch once more; the tab then shows a
button for it.

The **Kick** tab shows the emotes of channels you are subscribed to among the Kick
channels in your list. StreamChat asks kick.com for each of them whether your
account has a subscriber badge, which it tells without a login. Subscriber emotes
of the open channel are hidden if you are not subscribed to it.

To get the emotes of all your subscriptions and your collectibles, log in to
kick.com: click the button in the tab, or **Settings → Accounts → Kick Emotes...**.
Either log in with the browser window this opens (needs Chrome, Chromium, Edge,
Brave or Vivaldi; `STREAMCHAT_BROWSER` sets another program), or paste the
`session_token` cookie of kick.com from your own browser. This login gives full
access to your Kick account: StreamChat keeps it unencrypted in its local
database, which only your user can read, and sends it only to kick.com.

The smiley next to each account in the sidebar shows how many emotes are loaded.
A `!` means that some are missing: point at it for the reason, click it to log in
or try again. If the login of the chat no longer works, the account shows
**Login expired**; click it to log in again.

## API proxy

Set `STREAMCHAT_PROXY_URL` to use a custom API proxy (default:
`http://localhost:8688`, or what the CMake option `STREAMCHAT_DEFAULT_PROXY_URL` of
the build says). The endpoint is read when requests are made, so local workflow tests
can use an isolated proxy on an allocated port.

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
`http://localhost:8688/twitch/callback` and Kick's as
`http://localhost:8688/kick/callback`. `PORT` changes both redirect URIs, and
`PUBLIC_URL` replaces `http://localhost:8688` on a public server (see
[api_proxy/README.md](api_proxy/README.md#deployment)).

For a login the app listens on a free port of `127.0.0.1`. The proxy sends the
browser there with a one-time code, which the app exchanges for the tokens. So the
browser must run on the same computer as the app.
OAuth sessions stay in memory, so run only one instance of the proxy.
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
Their Linux binary requires compatible system Qt/runtime libraries;
[release packages](#install) don't.

## License

MIT; see [LICENSE](LICENSE).

The `STREAMCHAT_TWITCH_IRC_URL` environment variable selects a custom Twitch IRC
WebSocket endpoint for local protocol fixtures; it is read when a provider is
created. Without it, the standard Twitch endpoint is used.
