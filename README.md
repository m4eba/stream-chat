# Stream Chat

A fast, native desktop chat client for Twitch and Kick built with Qt 6.

## Features

- **Multi-Platform Chat**: Connect to Twitch and Kick chat rooms
- **Third-Party Emotes**: Full support for BetterTTV, 7TV, and FrankerFaceZ emotes
- **Real-Time Updates**: 7TV real-time emote updates via WebSocket
- **Multiple Tabs**: Open multiple chat rooms in tabs with drag-to-reorder
- **Favorites**: Save your favorite channels for quick access
- **Message History**: Configurable message history limit

## Requirements

- Qt 6.2 or later
- CMake 3.16 or later
- C++17 compatible compiler

### Qt Modules Required

- Qt Core
- Qt Gui
- Qt Widgets
- Qt Network
- Qt WebSockets
- Qt Sql
- Qt Concurrent

## Building

```bash
# Create build directory
mkdir build && cd build

# Configure
cmake ..

# Build
cmake --build .

# Run
./StreamChat
```


## Project Structure

```
src/
├── core/
│   └── models/          # Data models (ChatMessage, Emote, Channel, etc.)
├── database/            # SQLite database layer
├── providers/
│   ├── twitch/          # Twitch IRC and API integration
│   └── kick/            # Kick chat integration
├── emotes/              # Third-party emote providers
├── services/            # Application services (AccountManager, ChatTabManager)
└── ui/                  # Qt Widgets UI components
```

## License

MIT License - See LICENSE file for details.
