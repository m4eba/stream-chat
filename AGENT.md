# StreamChat

A Qt-based multi-platform chat client for Twitch and Kick. Features custom-painted chat rendering with full emote support (7TV, BTTV, FFZ, native platform emotes), animated emotes, badges, and an integrated emote picker.

## Features

- **Multi-platform**: Twitch and Kick chat support
- **Emote support**: 7TV, BetterTTV, FrankerFaceZ, native platform emotes, Twemoji
- **Custom chat renderer**: High-performance painted chat view with proper text wrapping
- **Emote picker**: Searchable grid with tabs per provider
- **Multi-account**: Connect to multiple accounts/channels simultaneously
- **Sidebar**: Channel list with drag-drop reordering and filtering
- **Video player**: Optional stream playback (requires libmpv and the FFmpeg libraries)

---

# Build Instructions

## Prerequisites

- Qt 6.x (with QtWidgets, QtNetwork, QtWebSockets, QtSql)
- CMake 3.20+
- Make
- libcurl development headers
- C++17 compiler

## Build Steps

```bash
# Configure
cmake -B build

# Build
cmake --build build -j$(nproc)
```

**Note**: First build takes longer as it compiles curl-impersonate from source.

## Run

```bash
./build/StreamChat
```

## API Proxy

The app uses a local API proxy for Twitch/Kick API calls. Start it before running:

```bash
cd api_proxy
npm install  # first time only
node server.js
```

Proxy runs on `http://localhost:8688`

## Project Structure

- `src/core/` - Core models (Channel, ChatMessage, Emote, etc.)
- `src/ui/` - Qt widgets (MainWindow, ChatWidget, EmotePicker, etc.)
- `src/ui/split/` - Panes of a tab; `register_views.cpp` lists what they can show (see "Views" in `doc/ARCHITECTURE.md`)
- `src/ui/views/` - Pages that are neither chat nor video, e.g. the model status
- `src/ui/chat/` - Custom painted chat rendering (ChatPaintView, MessageLayout)
- `src/emotes/` - Third-party emote providers (7TV, BTTV, FFZ)
- `src/providers/` - Platform providers (Twitch, Kick chat/auth/API)
- `src/services/` - Services (ImageCache, SettingsManager, CurlMultiHandler)
- `src/database/` - SQLite DAOs
- `src/translation/` - Chat translation, queue and client of the translation server
- `src/player/` - Stream playback: HLS download, libmpv view, sound for the captions
- `src/captions/` - Stream captions: client of the speech recognition server, timing
- `src/whisper/` - Speech recognition server `StreamChatWhisper` (own process, whisper.cpp and parakeet.cpp)
- `src/translation_server/` - Translation server `StreamChatTranslator` (own process): OpenAI, Claude, Codex, Claude Code, or Hy-MT3 with llama.cpp
- `src/local_models/` - What both servers share: model downloads, process handling, message frames
