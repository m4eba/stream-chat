# Desktop UI and workflow tests

The desktop tests link `StreamChatDesktop`, the same production library used by
`StreamChat`. They create the real main window, tab bar, split container, chat
input, settings dialog, and player cells. The former dummy-widget and
unconditional-assertion suites have been replaced.

## Run

Install `xvfb`, `xauth`, `xdotool`, and `libgl1-mesa-dri` alongside the normal Qt
build dependencies. Configure with `BUILD_TESTING=ON`, build, then run:

```bash
ctest --test-dir build -L desktop-e2e --output-on-failure
ctest --test-dir build --output-on-failure --parallel 2
```

CTest starts a private Xvfb display for each desktop test executable. The tests
never automate the user's desktop. Native mouse drags use XTest through
`xdotool`, exercising `QDrag::exec`, MIME negotiation, drop handlers, and the
source's completion logic. Receiver/menu rejection cases also dispatch Qt drag
and drop events directly to production widgets.

## Coverage

- Player-label drops at all four grid edges, tab-to-player and pane-to-player
  copies, original source retention, empty cells, self drops, cancellation,
  invalid payload rejection, and the window-border menu.
- Tabs, panes and players dropped outside the app: on the empty desktop and on the
  window of another process (`foreign_drop_target`) that moves, copies or refuses them.
- Channel-tab drops onto chat split edges, split orientation/order, Escape
  cancellation outside a window, normal tear-out/close, and restored split layout/name after restart.
- The blue preview of a drop, by its pixels, over every kind of pane and at the edges of a tab.
- Real Twitch WebSocket connection/reconnection and IRC parsing, delivery to
  `ChatPaintView`, keyboard/send-button submissions, replies, and read-only input.
- Live-status HTTP polling through the sidebar into standalone and split-tab dots.
- Settings Apply/Cancel, linked-account selection/removal, account isolation,
  and restored settings/accounts/layouts in a new OS process.
- Real tab selection/order/names, sidebar state, input behavior, painted history
  limits, and pane replacement/removal.

Each suite uses temporary SQLite and settings paths. A loopback HTTP proxy blocks
public HTTP/TLS requests and supplies API fixtures; a local WebSocket server
speaks IRC to production Twitch providers. OAuth browser authorization and real
Kick/Twitch availability are not exercised. Player tests verify widgets and grid
behavior with offline streams, not video decoding or playback quality.

The `desktop_session_probe` helper writes a session using production services and
widgets, exits, then a second process reloads that session. Restart assertions
compare the persisted IDs, split tree, tab names, accounts, and settings.
