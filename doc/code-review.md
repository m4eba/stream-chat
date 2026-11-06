# Codebase review

Reviewed the desktop and mobile source inventories, platform providers, auth and
proxy services, persistence/migrations, shared layout/state models, rendering and
logging paths, test/build infrastructure, and Android packaging. Vendored
curl-impersonate code is treated as a pinned upstream dependency.

## Findings addressed

- **Account isolation:** an inactive account's refresh could replace the active
  account's token in memory. Refreshes now retain their account identity, preserve
  omitted refresh tokens, and process queued accounts after success or failure.
  Activating a different platform's account fails without changing existing state.
- **Database initialization/migrations:** fresh databases omitted Kick's cache
  table. Current tables were created before legacy migrations, and independently
  committed migrations could leave partially upgraded data. Migrations now run
  transactionally before current schema repair, reject future schemas, and avoid
  foreign-key cascades while rebuilding tables. Regression tests cover v6 layout
  migration, preserved history, and rollback/retry. Database files use owner-only
  permissions.
- **Message restore/search:** Kick history was restored as Twitch, numeric DB
  channel IDs replaced platform channel IDs, and most message types were lost.
  Restore and search now share one decoder, order equal timestamps consistently,
  and interpret search wildcards literally. Invalid pagination limits are rejected.
- **Kick connection state:** indefinite ID caching could reuse outdated chatroom
  IDs. Missing API fields became `0`, large IDs overflowed, and the provider
  reported connected before subscription confirmation. Cache entries now expire,
  identifiers are checked as 64-bit values, and the expected subscription must be
  acknowledged. The Pusher key matches the reference logger project; changing it
  without evidence would not fix these issues.
- **Provider lifecycle:** explicit disconnects could initiate reconnects; pending
  HTTP callbacks could access a deleted provider or reopen a disconnected channel.
  Disconnect/retry timers and callbacks now respect provider lifetimes and channel
  generations. Pusher heartbeats are handled. Twitch tag escapes are decoded in a
  single pass, and outgoing IRC messages/reply IDs reject command injection.
- **HTTP:** zero-duration curl timers could reenter libcurl, completed requests
  remained registered while invoking callbacks, HTTP errors looked successful,
  and impersonation targets were discarded. Timers now schedule through Qt,
  callbacks run after handle cleanup, HTTP errors propagate, and targets reach
  the backend. Context-bound callbacks protect emote, badge, and video providers.
- **OAuth/proxy:** generic cache persistence included OAuth sessions/tokens;
  callback HTML sent tokens to arbitrary browser openers; callback states could
  be reused or cross platform boundaries. Sessions are excluded on persistence
  and load, callbacks consume states, and polling consumes tokens once. Token
  fragments and request queries are excluded from logging. Cache TTL boundaries
  and HTTP metrics counting/cardinality are corrected. npm dependencies were
  updated to clear the dependency audit, including the Zod 4/Vitest 5 migrations.
- **UI/state:** split layouts could contain cycles, missing/duplicate nodes, or
  unsupported versions. Deserialization validates the graph and traversal is
  bounded. Connection keys have defined defaults and validated parsing. The
  mobile message model owns its snapshot, so bounded history still updates
  views after reaching its limit. Canceled queued subscriptions are removed.
  A nonexistent pooled-player type prevented QML startup; unused pool code was
  removed, and the split-tree model was separated from its visual container.
  Flow layout fixes cover exact-width wrapping and non-widget items. Logging
  rejects channel-path traversal and flattens line breaks. Numeric settings
  enforce valid lower bounds.
- **Build/Android:** hardcoded Qt paths, outdated Gradle integration, missing
  OpenSSL inputs, and a host QML executable/module-directory collision were
  corrected. Unused renderer material stubs were removed. Larger touched provider,
  schema, sync, and CMake files were split into focused implementation files.

## Test scope

The original 43 C++ test executables passed, but many checked fixture structs,
Qt's own widgets, or unconditional assertions rather than application behavior.
The proxy initially had no runnable tests. Replaced the database, connection-key,
and settings tests with production-code assertions; added provider servers,
HTTP lifecycle, migration, account refresh, message persistence, sync validation,
QML startup and tree operations,
flow geometry, and logging regression tests. Proxy tests cover real cache and
middleware behavior and controller flows with mocked upstream OAuth services. Platform API tests
verify concurrent app-token requests share a single refresh and failures allow
retry. Proxy coverage includes every source file rather than only imported code.

`tests/fixtures/kick_pusher_frames.jsonl` comes from the reference
`stream-chat-log` project's September 2026 captured/sanitized protocol fixtures.
The provider tests do not contact public platform servers or send chat messages.
Protocol references: [Pusher WebSockets protocol](https://pusher.com/docs/channels/library_auth_reference/pusher-websockets-protocol/).

## Limits and remaining work

- No claim of exhaustive correctness or coverage. Historical placeholder tests
  remain outside the replaced suites; their previous “comprehensive” reports
  should not be treated as current verification.
- Local protocol tests verify behavior against captured frames, not availability
  of live Kick/Twitch services. Cloudflare and undocumented platform changes can
  still break runtime access. Authenticated live sends require a separate manual
  check using an account and channel the tester controls.
- Legacy QR sync is obfuscation with an embedded key, not authenticated encryption.
  It cannot enforce expiry against a malicious code author. A secure replacement
  needs a separate pairing protocol and compatibility plan.
- Account tokens remain in local SQLite/settings rather than an OS credential
  vault. Owner-only DB permissions and disabled Android backup reduce exposure;
  they do not encrypt credentials at rest.
- Several pre-existing UI/controller files exceed 500 lines. Broad rewrites based
  only on model age would introduce risk without establishing equivalent behavior.
  Remaining splits should follow targeted feature tests.
- Android packaging CI does not replace testing rendering, permissions, playback,
  background audio, and reconnect behavior on an actual device. Desktop QML
  smoke tests cannot validate the Android graphics/JNI path.
- Compatibility is validated on Linux and Android. This change does not introduce
  Windows/macOS build guarantees or production deployments.
