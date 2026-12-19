# Stream-Chat-Qt Architecture

## Table of Contents
1. [Application Structure](#1-application-structure)
2. [Data Models](#2-data-models)
3. [Data Storage & Ownership](#3-data-storage--ownership)
4. [Services](#4-services)
5. [UI Components](#5-ui-components)
6. [Drag & Drop System](#6-drag--drop-system)
7. [Connection Management](#7-connection-management)
8. [Split View System](#8-split-view-system)
9. [Key Data Flows](#9-key-data-flows)
10. [Key Files Summary](#10-key-files-summary)

---

## 1. Application Structure

### Entry Point
**File**: `/src/main.cpp`

Initialization order:
1. QApplication with metadata (StreamChat 1.0.0)
2. Database singleton
3. SettingsManager singleton
4. AccountManager singleton
5. ChannelStore singleton (loads sidebar channels from DB)
6. ChatTabManager singleton
7. ImageCache singleton
8. MainWindow creation and show

### Component Hierarchy
```
MainWindow (QMainWindow)
├── QSplitter (Horizontal)
│   ├── ChannelSidebar
│   │   ├── Filter buttons (All, Live, Offline, Favorites)
│   │   ├── Search bar
│   │   ├── Channel list (scrollable)
│   │   ├── Accounts section
│   │   └── Add/Settings buttons
│   └── Chat area (QWidget)
│       ├── FlowTabBar (tab management)
│       └── SplitContainer (single or multi-pane display)
│           ├── Single mode: shows one ChatWidget
│           └── Split mode: shows SplitTree of panes
```

---

## 2. Data Models

Located in `/src/core/models/`

### ChatMessage
Represents a single chat message.

| Field | Type | Description |
|-------|------|-------------|
| `id` | QString | Unique message ID per platform |
| `channelId` | QString | Channel where message was sent |
| `user` | ChatUser | Sender information |
| `rawContent` | QString | Original unprocessed text |
| `platform` | PlatformType | Twitch/Kick/YouTube |
| `timestamp` | QDateTime | When received |
| `messageType` | MessageType | Chat, Action, System, Subscription, Raid, etc. |
| `fragments` | vector<MessageFragment> | Parsed content (Text, Emote, Mention, Link) |
| `isDeleted` | bool | Whether message was deleted |
| `replyToId` | QString | Parent message ID for replies |
| `nativeEmotes` | map | Platform-native emote positions |

### Channel
Represents a broadcast channel.

| Field | Type | Description |
|-------|------|-------------|
| `id` | QString | Channel identifier |
| `name` | QString | Channel name (login) |
| `displayName` | QString | Formatted display name |
| `platform` | PlatformType | Platform enum |
| `isLive` | bool | Currently streaming |
| `viewerCount` | int | Current viewers |
| `gameName` | QString | Current game/category |
| `profileImageUrl` | QUrl | Channel avatar |
| `isFavorite` | bool | User favorited |

### ChatUser
Represents a chat participant.

| Field | Type | Description |
|-------|------|-------------|
| `id` | QString | User identifier |
| `username` | QString | Login name |
| `displayName` | QString | Formatted name |
| `color` | QColor | Chat color |
| `badges` | list<UserBadge> | Mod, sub, broadcaster, etc. |
| `isModerator` | bool | Is channel mod |
| `isSubscriber` | bool | Is channel subscriber |

### Emote
Represents an emote.

| Field | Type | Description |
|-------|------|-------------|
| `id` | QString | Emote identifier |
| `code` | QString | Text trigger |
| `provider` | EmoteProvider | Twitch, BetterTTV, 7TV, FFZ, Kick, Emoji |
| `url1x/2x/4x` | QString | Scaled URLs |
| `isAnimated` | bool | Animated GIF/WebP |
| `width/height` | int | Base dimensions |

### ChatEvent (Abstract)
Subtypes: TimeoutEvent, BanEvent, UnbanEvent, ChatClearedEvent, MessageDeletedEvent, SubscriptionEvent, RaidEvent

### Enums
- **ConnectionState**: Disconnected, Connecting, Connected, Reconnecting, Error
- **PlatformType**: Twitch, Kick, YouTube
- **AuthState**: AnonymousAuthState, AuthenticatedAuthState

---

## 3. Data Storage & Ownership

### Database Layer (`/src/database/`)

**SQLite** with schema versioning (currently v7).

#### Tables
| Table | Purpose | Key Columns |
|-------|---------|-------------|
| `channels` | Sidebar entries (one per channel) | platform, channel_id, name, is_favorite, sidebar_order |
| `tabs` | Open tabs with split layouts | tab_order, split_tree (JSON) |
| `accounts` | User accounts and tokens | platform, user_id, access_token, refresh_token |
| `messages` | Message persistence | message_id, channel_id, content |
| `emote_usage` | Emote usage tracking | emote_code, channel_id, account_id, use_count |

#### DAOs
| DAO | Stores | Key Methods |
|-----|--------|-------------|
| ChannelDao | Sidebar channels | getAllChannels, insert, setFavorite, updateSidebarOrder |
| TabDao | Open tabs | getAllTabs, insert, delete, updateSplitTree |
| AccountDao | User accounts | getAllAccounts, updateTokens, setActive |
| MessageDAO | Chat messages | - |
| EmoteUsageDAO | Emote usage | - |

### In-Memory Ownership

#### ChatConnectionManager (Singleton)
**Owns**: All active `ChatConnection` objects

```cpp
struct ChatConnection {
    ChatProvider* provider;      // Owns the platform connection
    ConnectionKey key;           // platform + channelId + accountId
    QString channelName;
    QSet<int> subscribers;       // Tab IDs subscribed
    ConnectionState state;
    QList<ChatMessage> messages; // SHARED across all tabs!
    QSet<QString> timedOutUsers;
};
```

**Key Insight**: Multiple tabs with identical `ConnectionKey` share ONE connection and message history.

#### ChatTabManager (Singleton)
**Owns**: `QList<ChatTab>` - all open tabs

```cpp
struct ChatTab {
    int dbId;
    SplitTree splitTree;    // Tree of panes (single leaf for simple tab, multi-leaf for split)
    int accountId;          // Default account (0 = anonymous)
    QColor accountColor;

    // Helpers
    QList<ConnectionKey> connectionKeys() const;  // All connections in tree
    ConnectionKey primaryConnectionKey() const;   // First leaf for display
    const QList<ChatMessage>& messages() const;   // Via connection manager
};
```

**Key Insight**: Tabs contain a tree of panes, each pane references a shared connection. Channel info cached separately in `m_channelCache`.

#### ImageCache (Singleton)
**Owns**:
- `QHash<QString, QPixmap>` - static images
- `QHash<QString, QMovie*>` - shared QMovie instances (10-second eviction)

#### ChannelStore (Singleton)
**Owns**: Sidebar channel list with ordering independent from tabs.

```cpp
struct SidebarChannel {
    ChannelKey key;           // platform + channelId
    QString name;
    QString displayName;
    bool isFavorite;
    int sidebarOrder;         // Independent from tab order
    // Runtime state
    bool isLive;
    int viewerCount;
    QSet<int> openAccountIds; // Which accounts have tabs open
};
```

**Key Signals**:
- `channelAdded(key)` - New channel added to sidebar
- `channelRemoved(key)` - Channel removed from sidebar
- `channelUpdated(key)` - Channel properties changed
- `channelKeyChanged(oldKey, newKey)` - Channel ID resolved (e.g., username → numeric ID)
- `liveStatusChanged(key)` - Live/offline status changed

**Channel ID Resolution**: When a platform resolves a channel name to its numeric ID (e.g., Kick username "foo" → ID "12345"), `updateChannelId()` re-keys the channel and emits `channelKeyChanged` so sidebar tiles can update their keys.

#### Other Singletons
- **SettingsManager**: QSettings wrapper
- **BadgeCache**: Badge URL lookup
- **EmoteCache**: Unified emote lookup across providers
- **AccountManager**: Auth states and providers

---

## 4. Services

### ChatConnectionManager
Central hub for chat connections.

**Key Methods**:
```cpp
subscribe(tabId, key, channelName)   // Tab subscribes to connection
unsubscribe(tabId, key)              // Tab unsubscribes
sendMessage(key, message)            // Route outgoing message
messages(key)                        // Access shared message list
```

**Rate Limiting**:
- Platform-specific delays (configurable)
- Concurrent connection limit
- Queue-based processing (100ms timer)

**Message Flow**:
```
ChatProvider → ChatConnectionManager → ChatTabManager → MainWindow → ChatWidget
```

### ChatTabManager
Routes messages from connections to tabs.

**Key Methods**:
```cpp
openTab(platform, channelId, channelName, accountId)
closeTab(index)
sendMessage(tabIndex, message)
```

**Emote Integration**:
- Listens to EmoteCache signals
- Re-parses messages when new emotes load
- Emits `messagesUpdated(tabIndex)`

### SettingsManager
Persistent settings via QSettings.

**Categories**: Appearance, chat behavior, connection settings, auth, UI state, split layout

### ImageCache
Async image loading with caching.

**Lifecycle**:
- Images: Cached indefinitely
- Movies: 10-second eviction after last access

### EmoteCache
Unified emote lookup.

**Providers**: Twitch, BetterTTV, 7TV, FFZ, Kick
**Signals**: `globalEmotesLoaded()`, `channelEmotesLoaded(channelId)`

---

## 5. UI Components

### MainWindow
Top-level orchestrator.

**Key Responsibilities**:
- Create/destroy ChatWidgets for tabs
- Route signals between services and UI
- Manage split layout persistence

### FlowTabBar
Horizontal draggable tab bar.

**Structure**:
```
FlowTabBar
└── FlowLayout (custom)
    └── DraggableTabWidget (per tab)
        ├── Color indicator
        ├── Live indicator
        ├── Tab button
        ├── Player/Close buttons
```

**Drag Source**: Creates MIME data for splits

### ChannelSidebar
Channel list and account management.

**Sections**: Filters, search, channel tiles, account tiles, action buttons

**Independence from Tabs**:
- Sidebar has its own ordering (via `ChannelStore`)
- Keyed by `ChannelKey` (platform + channelId), not tab index
- Reordering sidebar does NOT affect tab order
- Reordering tabs does NOT affect sidebar order
- Closing a tab does NOT remove the channel from sidebar
- Double-click on tile to switch/open tab (single-click is for drag start only)

**ChannelKey** (`src/core/models/channel_key.h`):
```cpp
struct ChannelKey {
    PlatformType platform;
    QString channelId;
};
```

### ChatWidget
Container for chat display + input.

```
ChatWidget
├── Connection status label
├── ChatPaintView (message display)
└── ChatInput (text input)
```

### ChatPaintView
Custom-painted message display.

**Features**:
- Virtual scrolling (only renders visible)
- Text selection
- Animation playback
- Message batching (50ms)
- Configurable message limit

---

## 6. Drag & Drop System

### MIME Types
Two separate MIME types for independent ordering:

| MIME Type | Purpose |
|-----------|---------|
| `application/x-streamchat-channel` | Tab/pane dragging for split view |
| `application/x-streamchat-sidebar` | Sidebar reordering (independent from tabs) |

### Tab/Pane Drag Format (QDataStream)
```
tabIndex (int)
channelName (QString)
displayName (QString)
platform (int)
```

### Sidebar Drag Format (QDataStream)
```
platform (int)
channelId (QString)
sidebarIndex (int)
```

### Drag Sources
1. **FlowTabBar**: Tab dragging (`x-streamchat-channel`)
2. **SplitPaneHeader**: Pane dragging (`x-streamchat-channel`)
3. **ChannelTileWidget**: Sidebar reordering (`x-streamchat-sidebar`)

### Drop Targets
1. **SplitContainer**: Creates/expands splits (accepts `x-streamchat-channel`)
2. **SplitPane**: Split or replace pane (accepts `x-streamchat-channel`)
3. **ChannelSidebar**: Reorder channels (accepts `x-streamchat-sidebar`)

### Drop Zones
```
      Top (25%)
    +---------+
L   | Center  |   R (20% each)
    +---------+
     Bottom (25%)
```

- **Center**: Replace current pane
- **Edges**: Split in that direction

---

## 7. Connection Management

### Provider Interface
```cpp
class ChatProvider {
    virtual void connectToChannel(channelId, channelName);
    virtual void sendMessage(message);

signals:
    messageReceived(ChatMessage);
    eventReceived(ChatEventPtr);
    connectionStateChanged(ConnectionState);
};
```

### Implementations
- **TwitchChatProvider**: IRC-based
- **KickChatProvider**: WebSocket-based

### Connection Lifecycle

1. **Tab opens** → `ChatTabManager::openTab()`
2. **Subscribe** → `ChatConnectionManager::subscribe()`
   - Reuse existing connection OR create new (if rate allows)
3. **Provider connects** → Emits `connectionStateChanged(Connected)`
4. **Messages flow** → Provider → ConnectionManager → TabManager → UI
5. **Tab closes** → `unsubscribe()` → Destroy if no subscribers

### Shared Connection Model
- Same `ConnectionKey` = same connection
- Shared message history
- No socket duplication

---

## 8. Split View System

### SplitTree
Tree-based layout representation.

```cpp
struct SplitNodeData {
    QUuid id;
    SplitDirection direction;  // None (leaf), Horizontal, Vertical

    // Leaf: ConnectionKey
    // Branch: childA, childB, splitRatio
};
```

### SplitContainer
Displays tree as widgets.

**Modes**:
1. **Single**: One ChatWidget (tab has single-leaf SplitTree)
2. **Split**: Recursive SplitPane/SplitNode hierarchy (tab has multi-leaf SplitTree)

**Transitions**:
```cpp
enterSplitMode(key, channelName)  // Creates initial pane
exitSplitMode()                   // Returns to single mode
setCurrentTab(index)              // Loads tab's split tree (single or multi-pane)
loadSplitTree(tree)               // Rebuilds UI from tree data
```

### Persistence
Split layouts are persisted **per-tab** in the database via `TabDao`.

**Storage**:
- Table: `tabs`
- Column: `split_tree` (JSON)
- Format: JSON tree with nodes array and root ID

**JSON Format**:
```json
{
  "version": 1,
  "rootId": "uuid-of-root",
  "nodes": [
    {"id": "uuid", "type": "leaf", "platform": 0, "channelId": "123", "accountId": 0},
    {"id": "uuid", "type": "branch", "direction": "horizontal", "childA": "uuid", "childB": "uuid", "splitRatio": 0.5}
  ]
}
```

**Lifecycle**:
```
Tab Switch:
  SplitContainer::setCurrentTab(index)
    → Get tab's SplitTree from ChatTabManager
    → If multi-leaf: loadSplitTree() → rebuild UI
    → If single-leaf: show single ChatWidget

Split Change:
  User drags/splits/closes pane
    → SplitContainer updates m_tree
    → emit splitLayoutChanged()
    → MainWindow syncs to ChatTabManager::setSplitTree()
    → TabDao::updateSplitTree() persists to DB

Ratio Change:
  User drags splitter
    → SplitNode::onSplitterMoved()
    → emit splitRatioChanged()
    → SplitContainer updates m_tree
    → Same persistence flow as above
```

**Current Behavior**:
- Each tab has its own independent split layout ✓
- Split layouts survive app restart ✓
- Switching tabs restores that tab's split layout ✓
- Split ratios are persisted and restored ✓

### SplitPane
Individual pane with header + ChatWidget.

- Creates independent connection subscription
- Handles drop zones for further splitting
- Emits `splitRequested()` or `replaceRequested()`

### QueryView: HistoryView and FilterView

Content of a pane with `PaneContentType::Query`: a `SearchBar` with a list of messages.
`HistoryView` searches the saved logs, `FilterView` follows the open chats. The query
(`MessageQuery`) is stored in the pane's own `ConnectionKey` as `@search/<base64url JSON>` or
`@filter/...`, so tabs, drags, saved layouts and detached windows carry it without extra fields.
`ConnectionKey::isQuery()` keeps such keys away from connections, emote loading, the sidebar and
the video player.

```
type in the SearchBar → MessageQuery parses the words and modifiers (from:, in:, ...)
    → QueryView::queryChanged → SplitPane updates its key and header
    → SplitContainer::onPaneQueryChanged → split tree saved, tab renamed
search → searchChatLogs() on a worker thread (newest day first, stops at the limit)
    → raw log lines go through the same TwitchMessage/KickMessage parsers as live chat
filter → LiveFilters::subscribe() starts with the messages in memory
    → ChatTabManager::messageReceived → LiveFilters::matched → FilterView
```

A row's context button (`ChatPaintView::contextClicked`) adds the messages around it.
`findLogContext()` finds the place in the log files by time, with a binary search, and
`insertLogContext()` merges the messages into the list. `QueryView` keeps them per entry until
the query changes or the pane is rebuilt.

`LiveFilters` keeps its own copies of the matches, up to the message history limit, so they stay
when the chat drops them. Tabs subscribe to their filters through `ChatConnectionManager` like to
a chat, so a filter also collects while its tab isn't shown. `FilterWindow` is the floating
window around a `FilterView` that a clicked name opens.

### SplitNode
QSplitter wrapper for recursive layout.

- Horizontal or Vertical orientation
- Two child widgets
- Tracks split ratio with deferred application (ratio stored as pending until widget is shown)
- Emits `splitRatioChanged` when user drags splitter

---

## 9. Key Data Flows

### Message Reception
```
ChatProvider
    ↓ messageReceived(ChatMessage)
ChatConnectionManager
    ↓ appendMessage(key, msg)
    ↓ emit messageReceived(key, msg)
ChatTabManager
    ↓ find tabs by key
    ↓ emit messageReceived(tabIndex, msg)
MainWindow
    ↓ ChatWidget::addMessage()
ChatPaintView
    ↓ Create MessageLayout
    ↓ Add to list
    ↓ Repaint
```

### Message Sending
```
ChatInput::onSendClicked()
    ↓ emit messageSubmitted(text)
MainWindow
    ↓ ChatTabManager::sendMessage(tabIndex, text)
ChatConnectionManager
    ↓ conn->provider->sendMessage(text)
```

### Split Creation
```
User drags tab to SplitContainer
    ↓ dropEvent() extracts MIME data
    ↓ enterSplitMode(key, channelName)
    ↓ Create tree with initial pane
    ↓ rebuildSplitView()
    ↓ emit tabConsumedBySplit()
MainWindow
    ↓ Remove tab from bar
```

---

## 10. Key Files Summary

| File | Purpose |
|------|---------|
| `src/main.cpp` | Entry point |
| `src/ui/main_window.cpp` | Top-level orchestration |
| `src/services/chat_connection_manager.cpp` | Connection management |
| `src/services/chat_tab_manager.cpp` | Tab management |
| `src/services/channel_store.cpp` | Sidebar channel management |
| `src/core/models/channel_key.h` | ChannelKey struct (platform + channelId) |
| `src/database/tab_dao.cpp` | Tab persistence with split tree JSON |
| `src/ui/flow_tab_bar.cpp` | Tab bar UI |
| `src/ui/channel_sidebar.cpp` | Sidebar UI |
| `src/ui/chat_widget.cpp` | Chat container |
| `src/ui/chat/chat_paint_view.cpp` | Message rendering |
| `src/ui/chat/find_bar.cpp` | Find bar (Ctrl+F) over the loaded messages of a view |
| `src/ui/split/split_container.cpp` | Split view container |
| `src/ui/split/split_pane.cpp` | Individual pane |
| `src/ui/split/split_tree.h` | Tree data structure |
| `src/ui/search/history_view.cpp` | Search over the saved chat logs |
| `src/ui/search/filter_view.cpp` | Live filter over the open chats |
| `src/ui/search/filter_window.cpp` | Floating filter that a clicked name opens |
| `src/ui/search/search_bar.cpp` | Input with suggestions, for search and filter |
| `src/core/models/message_query.cpp` | Parses the search and filter input |
| `src/services/chat_log_search.cpp` | Finds messages in the log files |
| `src/services/log_file.cpp` | Finds log files and parses their lines |
| `src/services/log_context.cpp` | Reads the messages around another one |
| `src/services/live_filters.cpp` | Collects matching messages of the open chats |
| `src/services/message_fragments.cpp` | Splits messages into text, emotes, mentions, links |
| `src/providers/twitch/twitch_chat_provider.cpp` | Twitch IRC |
| `src/providers/kick/kick_chat_provider.cpp` | Kick WebSocket |
| `src/emotes/emote_cache.cpp` | Emote management |

### Ownership Summary

| Object | Owner | Lifetime |
|--------|-------|----------|
| ChatMessage | ChatConnection | Until limit/age |
| ChatTab | ChatTabManager | While tab open |
| ChatConnection | ChatConnectionManager | While subscribers exist |
| ChatWidget | MainWindow | While tab open |
| SplitPane | SplitContainer | While pane visible |
| QMovie | ImageCache | 10s after last use |
