# Build Instructions

## Prerequisites

- Qt 6.x (with QtWidgets, QtNetwork, QtWebSockets, QtSql)
- CMake 3.16+
- Make
- libcurl development headers
- C++17 compiler

## Build Steps

```bash
# Configure (from project root)
cmake -B build

# Build (from project root)
cd build && make -j$(nproc)
```

## Run

```bash
./build/streamchat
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
- `src/chat/` - Chat rendering (ChatPaintView)
- `src/emotes/` - Emote providers (7TV, BTTV, FFZ, Twitch)
- `src/services/` - Services (ImageCache, SettingsManager, CurlMultiHandler)
- `src/database/` - SQLite DAOs
- `src/platforms/` - Platform-specific code (Twitch, Kick)
