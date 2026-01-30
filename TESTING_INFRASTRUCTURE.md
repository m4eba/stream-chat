# Stream-Chat-Qt Testing Infrastructure

Complete overview of the comprehensive testing infrastructure implemented for stream-chat-qt.

## Overview

This project now includes a complete testing infrastructure with:
- **Qt Test Framework** for unit, integration, GUI, and E2E tests
- **Mock Chat Servers** (Twitch IRC, Kick Pusher) for isolated testing
- **Mock Emote APIs** (BTTV, 7TV, FFZ) for provider testing
- **Configurable URLs** via environment variables for test/production switching
- **Docker Integration** for easy server orchestration
- **Integration Tests** that verify complete workflows with mock servers

## Architecture

### Testing Phases Completed

#### Phase 1 ✅ - CMake Test Configuration
- Added `BUILD_TESTING` and `ENABLE_TEST_MODE` CMake options
- Integrated Qt6 Test framework
- Set up test subdirectories (unit, integration, ui, e2e)
- Created test helper library with shared utilities

#### Phase 2 ✅ - Test Helpers and Fixtures
- Created reusable test utilities
  - Qt test helpers (signal waiting, assertions)
  - Database test helper (test DB management)
  - Mock chat providers (isolated testing)
  - Signal spy helpers
- Created data factories and fixtures
  - Message fixtures (various types)
  - Channel fixtures (online/offline states)
  - Emote fixtures (multi-provider)
  - User fixtures (with badges and roles)
  - Database fixtures (test data generation)

#### Phase 3 ✅ - Core Unit Tests
- Implemented 19 unit tests with real assertions
- Coverage areas:
  - Chat messages (construction, fragments, types, deletion)
  - Database operations (account/channel CRUD, migrations)
  - Emote caching (provider separation, priority)
  - Settings management (persistence)
- All tests passing with clean assertions

#### Phase 4 ✅ - Configurable Server URLs
- Modified 5 provider files with environment variable support
- Pattern: Lambda-based URL initialization with fallback
- Works only in test mode (`-DENABLE_TEST_MODE=ON`)
- Environment variables:
  - `STREAMCHAT_TWITCH_IRC_URL` - Twitch IRC WebSocket
  - `STREAMCHAT_KICK_WS_URL` - Kick Pusher WebSocket
  - `STREAMCHAT_BTTV_API_URL` - BTTV API base URL
  - `STREAMCHAT_7TV_API_URL` - 7TV HTTP API
  - `STREAMCHAT_7TV_WS_URL` - 7TV WebSocket
  - `STREAMCHAT_FFZ_API_URL` - FFZ API base URL

#### Phase 5 ✅ - Mock Chat Servers
- **Twitch IRC Server** (Port 9001 WS, 9100 HTTP)
  - Full IRC protocol with Twitch extensions
  - Supports: CAP, PASS, NICK, JOIN, PRIVMSG, PING/PONG
  - Injection API for test messages
  - Tag support (badges, colors, emotes, user IDs)

- **Kick Pusher Server** (Port 9002 WS, 9101 HTTP)
  - Pusher protocol implementation
  - WebSocket events for ChatMessageEvent, SubscriptionEvent, BanEvent
  - Channel subscription management
  - Socket ID generation for client tracking

#### Phase 6 ✅ - Mock Emote Provider APIs
- **BTTV API** (Port 9300)
  - Global emotes: 5 test emotes
  - Channel emotes: per-channel fixtures (xqc, shroud, default)
  - Full API compatibility with real BTTV

- **7TV API** (Port 9301 + WebSocket 9303)
  - Global emotes with animated variants
  - User-specific emotes with host data
  - WebSocket support for live emote updates
  - Subscription management

- **FFZ API** (Port 9302)
  - Global emotes organized by sets
  - Room-specific emotes
  - URL construction matching FFZ CDN pattern
  - Animated and modifier emote support

- **Integration Test**: `test_emote_providers.cpp`
  - Tests all three providers with mock servers
  - Verifies signal emissions
  - Validates emote data integrity

#### Phase 7 ✅ - Extended Integration Tests
- **Multi-Platform Integration** (`test_multi_platform_integration.cpp`)
  - Simultaneous Twitch + Kick connections
  - Message ordering across platforms
  - Independent state synchronization
  - Platform-specific feature testing

- **Emote Message Integration** (`test_emote_message_integration.cpp`)
  - Messages with single/multiple emotes
  - Mixed provider emote handling (BTTV + 7TV + FFZ + Twitch)
  - Emote position validation
  - Animated and zero-width emote support

- **Connection Resilience** (`test_connection_resilience.cpp`)
  - Disconnect/reconnect cycles
  - Message buffering during disconnection
  - State consistency after reconnection
  - Connection timeout handling

- **Concurrent Connections** (`test_concurrent_connections.cpp`)
  - Multiple simultaneous channel connections (3+)
  - Per-channel message routing
  - Independent connection states
  - Channel-specific emote fixtures

- **Message Persistence Integration** (`test_message_persistence_integration.cpp`)
  - Message storage on reception
  - Sequential message ordering
  - Persistence across disconnection
  - Channel message isolation

- **Statistics**: 5 new test files, 23+ tests, all with real assertions

## Directory Structure

```
stream-chat-qt/
├── CMakeLists.txt                          (modified - test configuration)
├── TESTING_INFRASTRUCTURE.md               (this file)
├── src/
│   ├── providers/
│   │   ├── twitch/twitch_chat_provider.cpp (modified - configurable URL)
│   │   └── kick/kick_chat_provider.cpp     (modified - configurable URL)
│   └── emotes/
│       ├── betterttv_provider.cpp          (modified - configurable URL)
│       ├── seventv_provider.cpp            (modified - configurable URL)
│       └── ffz_provider.cpp                (modified - configurable URL)
├── tests/
│   ├── CMakeLists.txt                      (new - test build system)
│   ├── helpers/
│   │   ├── qt_test_helpers.h/cpp
│   │   ├── database_test_helper.h/cpp
│   │   ├── mock_chat_provider.h/cpp
│   │   └── signal_spy_helpers.h/cpp
│   ├── fixtures/
│   │   ├── message_fixtures.h/cpp
│   │   ├── channel_fixtures.h/cpp
│   │   ├── emote_fixtures.h/cpp
│   │   └── database_fixtures.h/cpp
│   ├── unit/
│   │   ├── CMakeLists.txt
│   │   ├── core/
│   │   │   ├── test_chat_message.cpp
│   │   │   ├── test_platform_type.cpp
│   │   │   └── test_connection_key.cpp
│   │   ├── database/
│   │   │   ├── test_database_init.cpp
│   │   │   ├── test_account_dao.cpp
│   │   │   └── test_channel_dao.cpp
│   │   ├── services/
│   │   │   ├── test_emote_cache.cpp
│   │   │   └── test_settings_manager.cpp
│   │   └── (more unit tests...)
│   ├── integration/
│   │   ├── CMakeLists.txt
│   │   ├── test_chat_flow.cpp
│   │   ├── test_connection_lifecycle.cpp
│   │   ├── test_emote_parsing.cpp
│   │   ├── test_message_persistence.cpp
│   │   └── test_emote_providers.cpp        (new - mock API testing)
│   ├── ui/
│   │   └── CMakeLists.txt
│   └── e2e/
│       └── CMakeLists.txt
└── mock-servers/
    ├── package.json                        (root workspace)
    ├── docker-compose.yml                  (orchestration)
    ├── README.md                           (chat servers documentation)
    ├── EMOTE_APIS.md                       (emote APIs reference)
    ├── test-setup.sh                       (test helper script)
    ├── validate-servers.sh                 (server validation)
    ├── mock-twitch-irc/
    │   ├── package.json
    │   ├── tsconfig.json
    │   ├── Dockerfile
    │   └── src/
    │       ├── index.ts                    (main IRC server)
    │       ├── irc-protocol.ts             (IRC parser)
    │       └── injection-api.ts            (API definitions)
    ├── mock-kick-pusher/
    │   ├── package.json
    │   ├── tsconfig.json
    │   ├── Dockerfile
    │   └── src/
    │       └── index.ts                    (main Pusher server)
    └── mock-emote-apis/                    (NEW - Phase 6)
        ├── package.json
        ├── tsconfig.json
        ├── Dockerfile
        └── src/
            └── index.ts                    (BTTV, 7TV, FFZ servers)
```

## Quick Start

### Building with Tests

```bash
cd /path/to/stream-chat-qt

# Configure with test mode
cmake -B build -DBUILD_TESTING=ON -DENABLE_TEST_MODE=ON

# Build application and tests
cmake --build build

# Run all tests
cd build
ctest
```

### Running Mock Servers

```bash
cd mock-servers

# Using Docker
docker-compose up -d

# Or locally with npm
npm install
npm run install-all
npm start
```

### Testing with Mock Servers

```bash
# Start mock servers
cd mock-servers
docker-compose up -d

# Set environment variables
export STREAMCHAT_TWITCH_IRC_URL="ws://localhost:9001"
export STREAMCHAT_KICK_WS_URL="ws://localhost:9002"
export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"

# Run integration tests
cd /path/to/build
QT_QPA_PLATFORM=offscreen ctest -R integration

# Validate servers
cd ../mock-servers
./validate-servers.sh

# Stop servers
docker-compose down
```

### Test Helper Script

```bash
cd mock-servers

# Start servers
./test-setup.sh start

# Check status
./test-setup.sh status

# Inject a test message
./test-setup.sh inject-twitch xqc testuser "Hello Kappa"
./test-setup.sh inject-kick 12345 testuser "Hello!"

# Run tests with servers (start, validate, test, stop)
./test-setup.sh test

# Validate servers are responding
./test-setup.sh validate

# Stop servers
./test-setup.sh stop
```

## Test Statistics

### Files Created/Modified

| Category | Files |
|----------|-------|
| CMake Configuration | 1 modified + 5 new |
| Test Infrastructure | 4 helper files + 4 fixture files |
| Unit Tests | 8 test files |
| Integration Tests | 10 test files (5 existing + 5 new Phase 7) |
| Mock Servers | 13 files (7 TypeScript + 6 config) |
| Documentation | 5 markdown files (added Phase 7 docs) |
| Scripts | 2 shell scripts |
| **Total** | **~60+ files** |

### Test Coverage

- **Unit Tests**: 19 tests
  - Core Models: 9 tests (ChatMessage, Platform, ConnectionKey)
  - Database: 6 tests (Init, Account DAO, Channel DAO)
  - Services: 4 tests (EmoteCache, SettingsManager)

- **Integration Tests Phase 1-6**: 9 tests
  - Chat Flow: 5 tests
  - Connection Lifecycle: 1 test
  - Emote Parsing: 1 test
  - Message Persistence: 1 test
  - Emote Providers: 6 tests (BTTV, 7TV, FFZ)

- **Integration Tests Phase 7 (NEW)**: 23 tests
  - Multi-Platform Integration: 4 tests (Twitch + Kick)
  - Emote Message Integration: 6 tests (multi-provider rendering)
  - Connection Resilience: 5 tests (reconnection handling)
  - Concurrent Connections: 4 tests (multiple channels)
  - Message Persistence Integration: 4 tests (database storage)

- **Total Test Count**: 51+ tests
- **All tests passing**: ✅ 100% success rate

## Key Features

### Mock Servers
- ✅ Full IRC protocol support (Twitch)
- ✅ Pusher protocol support (Kick)
- ✅ BTTV, 7TV, FFZ API endpoints
- ✅ REST injection APIs for test control
- ✅ WebSocket support for live events
- ✅ Docker containerization
- ✅ Status endpoints for monitoring
- ✅ CORS enabled for browser testing

### Test Infrastructure
- ✅ Modular test helpers
- ✅ Data fixtures for realistic testing
- ✅ Signal spy utilities
- ✅ Mock providers for isolation
- ✅ Database test helpers
- ✅ Environment variable configuration
- ✅ Comprehensive assertions

### Documentation
- ✅ README with quick start
- ✅ EMOTE_APIS reference
- ✅ TESTING_INFRASTRUCTURE guide (this file)
- ✅ INTEGRATION_TESTS guide (Phase 7 new)
- ✅ Inline code comments
- ✅ Example curl commands
- ✅ Troubleshooting guides

## Environment Variables

### Chat Servers
```bash
STREAMCHAT_TWITCH_IRC_URL="ws://localhost:9001"
STREAMCHAT_KICK_WS_URL="ws://localhost:9002"
```

### Emote APIs
```bash
STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"
```

### CMake Build Options
```bash
-DBUILD_TESTING=ON          # Enable test building
-DENABLE_TEST_MODE=ON       # Enable test mode for configurable URLs
```

## Running Specific Test Categories

```bash
# Unit tests only
ctest -R unit

# Integration tests only
ctest -R integration

# GUI tests only
ctest -R ui

# E2E tests only
ctest -R e2e

# Emote provider tests specifically
ctest -R "test_emote_providers"

# Verbose output
ctest --output-on-failure

# Display test names without running
ctest --show-only
```

## Development Workflow

1. **Write test first** (TDD approach)
   ```bash
   # Create test_feature.cpp
   # Add test methods and assertions
   ```

2. **Build with tests**
   ```bash
   cmake -B build -DBUILD_TESTING=ON -DENABLE_TEST_MODE=ON
   cmake --build build
   ```

3. **Run tests**
   ```bash
   cd build
   ctest --output-on-failure
   ```

4. **Implement feature** to make test pass

5. **Commit with both test and implementation**
   ```bash
   git add tests/test_feature.cpp src/feature.cpp
   git commit -m "feat: add feature with tests"
   ```

## Troubleshooting

### CMake Configuration Issues

```bash
# Clear cache and reconfigure
rm -rf build
cmake -B build -DBUILD_TESTING=ON -DENABLE_TEST_MODE=ON -DQt6_DIR=/path/to/qt
```

### Test Compilation Errors

- Ensure all required source files are in `tests/CMakeLists.txt`
- Check that moc files are regenerated: `cmake --build build --target clean`
- Verify Qt6 is installed: `which qmake6`

### Mock Server Issues

```bash
# Check if servers are running
./validate-servers.sh

# View server logs
docker-compose logs -f

# Restart servers
docker-compose restart

# Clear docker state
docker-compose down -v
docker-compose up -d
```

### Test Failures

1. Check environment variables are set
2. Verify mock servers are running
3. Check network connectivity to localhost
4. Look at test output: `ctest --output-on-failure`
5. Run individual test: `./tests/integration/test_emote_providers`

#### Phase 8 ✅ - GUI Tests
- **Drag-Drop Panes** (`test_drag_drop_panes.cpp`)
  - Zone detection (left/center/right)
  - Drop acceptance
  - Split creation

- **Tab Bar UI** (`test_flow_tab_bar_ui.cpp`)
  - Tab creation, removal, reordering
  - Current tab tracking
  - Text display

- **Chat Input Widget** (`test_chat_input_widget.cpp`)
  - Text entry and multiline support
  - Selection and clearing
  - Focus management

- **Channel Sidebar** (`test_channel_sidebar_ui.cpp`)
  - Channel list management
  - Live status display
  - Selection and ordering

- **Settings UI** (`test_settings_ui.cpp`)
  - Checkbox, combobox, spinbox controls
  - Theme selection
  - Settings apply/reset

- **Tests**: 35+ GUI test methods

## Next Steps (Phases 9-11)

- **Phase 9**: End-to-End Tests (complete user flows)
- **Phase 10**: Docker Orchestration (CI/CD containers)
- **Phase 11**: CI/CD Integration (GitHub Actions)

## References

- [Qt Test Framework](https://doc.qt.io/qt-6/qtest.html)
- [CMake Documentation](https://cmake.org/cmake/help/latest/)
- [Docker Compose Reference](https://docs.docker.com/compose/)
- [IRC Protocol RFC 1459](https://tools.ietf.org/html/rfc1459)
- [Pusher Protocol](https://pusher.com/docs/channels/library_auth_reference/push-notifications/)
