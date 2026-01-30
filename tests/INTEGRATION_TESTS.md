# Integration Tests Documentation

Complete reference for integration tests in stream-chat-qt.

## Overview

Integration tests verify multi-component interactions and complete workflows. They use mock servers for isolated, repeatable testing without external dependencies.

## Test Categories

### 1. Chat Flow Tests (`test_chat_flow.cpp`)

Tests basic message reception and handling.

**Tests**:
- `testMessageReception()` - Single message reception
- `testMultipleMessages()` - Multiple messages in sequence
- `testMessageContent()` - Message content integrity
- `testProviderPlatform()` - Provider platform identification
- `testConnectionAndDisconnection()` - Connection lifecycle

**Requires**: Mock chat provider

**Example**:
```cpp
ChatMessage msg = Fixtures::simpleChatMessage("Hello world");
QSignalSpy spy(m_provider, SIGNAL(messageReceived(ChatMessage)));
m_provider->simulateMessage(msg);
QCOMPARE(spy.count(), 1);
```

### 2. Connection Lifecycle Tests (`test_connection_lifecycle.cpp`)

Tests connection establishment, state changes, and disconnection.

**Tests**:
- Connection state changes
- Reconnection behavior
- Channel subscription management
- Connection event signaling

**Requires**: Mock chat provider with state management

### 3. Emote Parsing Tests (`test_emote_parsing.cpp`)

Tests emote provider integration and message parsing with emotes.

**Tests**:
- Global emote loading
- Channel-specific emotes
- Mixed provider emotes
- Emote deduplication
- Emote URL validation

**Requires**: Emote fixtures, mock chat provider

### 4. Message Persistence Tests (`test_message_persistence.cpp`)

Tests message storage and retrieval from database.

**Tests**:
- Message storage on reception
- Database queries
- Message ordering
- Channel isolation
- Persistence across disconnection

**Requires**: Database test helper, mock chat provider

### 5. Emote Provider Tests (`test_emote_providers.cpp`) - **With Mock Servers**

Tests all three emote providers against mock servers.

**Tests**:
- `test_bttv_global_emotes()` - BTTV global emotes
- `test_bttv_channel_emotes()` - BTTV channel emotes
- `test_seventv_global_emotes()` - 7TV global emotes
- `test_seventv_channel_emotes()` - 7TV user emotes
- `test_ffz_global_emotes()` - FFZ global emotes
- `test_ffz_channel_emotes()` - FFZ room emotes

**Requires**: Mock servers running on ports 9300, 9301, 9302

**Environment Variables**:
```bash
export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"
```

### 6. Multi-Platform Integration Tests (`test_multi_platform_integration.cpp`) - **NEW - Phase 7**

Tests simultaneous connections to multiple platforms.

**Tests**:
- `test_simultaneous_twitch_and_kick_messages()` - Both platforms receiving
- `test_message_ordering_across_platforms()` - Message ordering per platform
- `test_platform_specific_features()` - Platform-specific functionality
- `test_connection_state_synchronization()` - Independent state tracking

**Scope**: Twitch and Kick chat servers, independent state

**Example**:
```cpp
MockChatProvider twitchProvider(this);
MockChatProvider kickProvider(this);

twitchProvider.connectToChannel("xqc", "xqc");
kickProvider.connectToChannel("adin", "adin");

// Send messages from both
twitchProvider.simulateMessage(msg1);
kickProvider.simulateMessage(msg2);
```

### 7. Emote Message Integration Tests (`test_emote_message_integration.cpp`) - **NEW - Phase 7**

Tests message rendering with emotes from multiple providers.

**Tests**:
- `test_message_with_single_emote()` - One emote in message
- `test_message_with_multiple_emotes()` - Multiple emotes
- `test_message_with_mixed_provider_emotes()` - BTTV + 7TV + FFZ + Twitch
- `test_emote_positions_in_message()` - Emote placement
- `test_animated_emote_handling()` - Animated emote support
- `test_zero_width_emote_handling()` - Modifier emotes

**Scope**: Message parsing, emote rendering, multiple providers

**Example**:
```cpp
QList<Emote> emotes = {
    Fixtures::twitchEmote("Kappa"),
    Fixtures::bttvEmote("catJAM"),
    Fixtures::seventvEmote("BANGER"),
    Fixtures::ffzEmote("PogChamp"),
};
ChatMessage msg = Fixtures::messageWithEmotes(emotes);
```

### 8. Connection Resilience Tests (`test_connection_resilience.cpp`) - **NEW - Phase 7**

Tests handling of disconnections and recovery.

**Tests**:
- `test_disconnect_and_reconnect()` - Basic reconnection
- `test_message_buffer_on_disconnect()` - Message handling during disconnect
- `test_state_consistency_after_reconnect()` - State integrity
- `test_multiple_disconnect_reconnect_cycles()` - Repeated cycles
- `test_connection_timeout_handling()` - Timeout recovery

**Scope**: Connection state machine, message queueing, recovery

**Example**:
```cpp
// Connect
m_provider->simulateConnectionStateChange(ConnectionState::Connected);

// Disconnect
m_provider->simulateConnectionStateChange(ConnectionState::Disconnected);

// Reconnect
m_provider->simulateConnectionStateChange(ConnectionState::Connected);
```

### 9. Concurrent Connections Tests (`test_concurrent_connections.cpp`) - **NEW - Phase 7**

Tests multiple simultaneous channel connections.

**Tests**:
- `test_multiple_channel_connections()` - 3+ channels connected
- `test_message_routing_to_correct_channels()` - Message isolation
- `test_independent_connection_states()` - Per-channel state
- `test_channel_specific_emotes()` - Per-channel fixtures

**Scope**: Multiple provider instances, connection isolation

**Example**:
```cpp
QList<MockChatProvider*> providers;  // 3 providers
for (int i = 0; i < 3; ++i) {
    providers[i]->connectToChannel(channels[i], channels[i]);
}
// Send to each, verify isolation
```

### 10. Message Persistence Integration Tests (`test_message_persistence_integration.cpp`) - **NEW - Phase 7**

Tests database persistence during active chat.

**Tests**:
- `test_message_stored_on_reception()` - Immediate storage
- `test_multiple_messages_sequential_storage()` - Order preservation
- `test_messages_persisted_across_disconnect()` - Durability
- `test_channel_message_isolation()` - Per-channel storage

**Scope**: Database operations, message lifecycle

**Note**: Currently documented with placeholder database calls; full implementation requires message persistence layer.

## Running Integration Tests

### All Integration Tests

```bash
cd /path/to/build
ctest -R integration --output-on-failure
```

### Specific Test Category

```bash
# Chat flow tests
ctest -R "test_chat_flow" --output-on-failure

# Emote providers (requires mock servers)
ctest -R "test_emote_providers" --output-on-failure

# Multi-platform tests
ctest -R "test_multi_platform" --output-on-failure

# Connection resilience tests
ctest -R "test_connection_resilience" --output-on-failure
```

### Single Test

```bash
# Run individual test
./tests/integration/test_emote_message_integration --verbose
```

## Mock Server Requirements

### Tests Requiring Mock Servers

| Test | Port(s) | Command |
|------|---------|---------|
| `test_emote_providers` | 9300, 9301, 9303, 9302 | All emote APIs |
| Others | None | Can run without servers |

### Starting Mock Servers

```bash
cd mock-servers

# Using Docker
docker-compose up -d

# Using npm locally
npm install
npm run start
```

### Setting Environment Variables

```bash
export STREAMCHAT_TWITCH_IRC_URL="ws://localhost:9001"
export STREAMCHAT_KICK_WS_URL="ws://localhost:9002"
export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"
```

### Validating Servers

```bash
cd mock-servers
./validate-servers.sh
```

## Test Data and Fixtures

### Message Fixtures

Located in `tests/fixtures/message_fixtures.h/cpp`:

- `simpleChatMessage()` - Basic message
- `messageWithBadges()` - Badges (moderator, vip, etc.)
- `messageWithEmotes()` - Emotes from fixtures
- `replyMessage()` - Reply to another message
- `deletedMessage()` - Deleted message
- `highlightedMessage()` - Highlighted message

### Emote Fixtures

Located in `tests/fixtures/emote_fixtures.h/cpp`:

- `twitchEmote()` - Twitch emote
- `bttvEmote()` - BTTV emote
- `seventvEmote()` - 7TV emote
- `ffzEmote()` - FFZ emote
- `animatedEmote()` - Animated emote
- `emoteForProvider()` - Provider-specific emote

### User Fixtures

- `moderatorUser()` - Moderator user
- `subscriberUser()` - Subscriber user
- `broadcasterUser()` - Broadcaster user
- `regularUser()` - Regular viewer

### Channel Fixtures

- `twitchChannel()` - Twitch channel
- `kickChannel()` - Kick channel
- `channelWithStream()` - Live channel
- `offlineChannel()` - Offline channel

## Common Patterns

### Testing with Signals

```cpp
QSignalSpy spy(provider, SIGNAL(messageReceived(ChatMessage)));
provider->simulateMessage(msg);
QCOMPARE(spy.count(), 1);
ChatMessage received = spy.at(0).at(0).value<ChatMessage>();
```

### Testing Connection States

```cpp
provider->simulateConnectionStateChange(ConnectionState::Connecting);
QCOMPARE(provider->connectionState(), ConnectionState::Connecting);

provider->simulateConnectionStateChange(ConnectionState::Connected);
QCOMPARE(provider->connectionState(), ConnectionState::Connected);
```

### Testing with Multiple Providers

```cpp
QList<MockChatProvider*> providers;
for (int i = 0; i < 3; ++i) {
    providers.append(new MockChatProvider(this));
}
// Use providers...
qDeleteAll(providers);
```

## Debugging Integration Tests

### Verbose Output

```bash
ctest -R integration --output-on-failure --verbose
```

### Run Single Test Executable

```bash
./tests/integration/test_emote_providers --verbose
```

### Check Mock Server Status

```bash
curl http://localhost:9100/status | jq
curl http://localhost:9101/status | jq
curl http://localhost:9300/status | jq
```

### Tail Mock Server Logs

```bash
docker-compose -f mock-servers/docker-compose.yml logs -f
```

## Test Statistics - Phase 7

### New Integration Tests

| Test File | Tests | Focus |
|-----------|-------|-------|
| `test_multi_platform_integration.cpp` | 4 | Twitch + Kick simultaneous |
| `test_emote_message_integration.cpp` | 6 | Message + emote rendering |
| `test_connection_resilience.cpp` | 5 | Disconnection recovery |
| `test_concurrent_connections.cpp` | 4 | Multiple channel isolation |
| `test_message_persistence_integration.cpp` | 4 | Database persistence |
| **Total Phase 7** | **23 tests** | **Extended workflows** |

### Complete Integration Test Count

- Existing tests: 5 (chat_flow, connection_lifecycle, emote_parsing, message_persistence, emote_providers)
- Phase 7 additions: 5 new test files with 23 tests
- **Total**: 10 integration test files with 28+ tests

## Future Integration Tests

- [ ] GUI widget interaction tests
- [ ] Drag-drop functionality tests
- [ ] Tab and split pane management
- [ ] Settings persistence integration
- [ ] Theme/appearance integration
- [ ] Keyboard shortcuts integration
- [ ] Accessibility testing
- [ ] Performance benchmarks
- [ ] Memory leak detection
- [ ] Stress testing with high message volume

## Best Practices

1. **Use fixtures** - Don't create test data manually
2. **Clear names** - Test names should describe what they verify
3. **Signal spies** - Use QSignalSpy for async testing
4. **Cleanup** - Always clean up resources in cleanupTestCase()
5. **Independence** - Tests should not depend on each other
6. **Isolation** - Mock servers provide isolation from real services
7. **Assertions** - Use clear, specific QCOMPARE/QVERIFY assertions
8. **Documentation** - Comment complex test scenarios

## Links

- [Qt Test Framework](https://doc.qt.io/qt-6/qtest.html)
- [QSignalSpy](https://doc.qt.io/qt-6/qsignalspy.html)
- [TESTING_INFRASTRUCTURE.md](../TESTING_INFRASTRUCTURE.md)
- [Mock Servers README](../mock-servers/README.md)
