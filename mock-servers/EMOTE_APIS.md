# Mock Emote Provider APIs

Complete reference for mock BTTV, 7TV, and FFZ servers used in testing.

## Server Ports

| Provider | HTTP Port | WebSocket Port | Purpose |
|----------|-----------|----------------|---------|
| BTTV | 9300 | - | Global & channel emotes |
| 7TV | 9301 | 9303 | Global, user emotes & live updates |
| FFZ | 9302 | - | Global & room emotes |

## BTTV API Reference

### Global Emotes

**Endpoint**: `GET /3/cached/emotes/global`

**Response**:
```json
[
  {
    "id": "54fa8e7e40d6d05d94e4476a",
    "code": "catJAM",
    "imageType": "gif",
    "animated": true
  },
  {
    "id": "5f3e4e5e40d6d05d94e4476b",
    "code": "pepeD",
    "imageType": "png",
    "animated": false
  }
]
```

### Channel Emotes

**Endpoint**: `GET /3/cached/users/twitch/{userId}`

**Parameters**:
- `userId`: Twitch user ID (numeric or username)

**Response**:
```json
{
  "channelEmotes": [
    {
      "id": "60a8d54b5f1b8c0017c00002",
      "code": "XQcOW",
      "imageType": "png",
      "animated": false
    }
  ],
  "sharedEmotes": []
}
```

**Test Channels**:
- `xqc`: Returns XQcOW, xqcK emotes
- `shroud`: Returns shroudView emote
- Default: Returns generic channelEmote1

## 7TV API Reference

### Global Emotes

**Endpoint**: `GET /v3/emote-sets/global`

**Response**:
```json
{
  "emotes": [
    {
      "id": "60ae8c8ec6b3984c87a07ba9",
      "name": "BANGER",
      "flags": 0,
      "animated": true,
      "data": {
        "animated": true,
        "host": {
          "url": "//cdn.7tv.app/emote/60ae8c8ec6b3984c87a07ba9",
          "files": [
            {
              "name": "1x.webp",
              "format": "WEBP",
              "width": 32,
              "height": 32
            },
            {
              "name": "2x.webp",
              "format": "WEBP",
              "width": 64,
              "height": 64
            }
          ]
        }
      }
    }
  ]
}
```

### User Emotes

**Endpoint**: `GET /v3/users/twitch/{userId}`

**Parameters**:
- `userId`: Twitch user ID (numeric)

**Response**:
```json
{
  "emote_set": {
    "id": "set_12345",
    "emotes": [
      {
        "id": "user_emote_1",
        "name": "userEmote1",
        "flags": 0,
        "data": {
          "animated": false,
          "host": {
            "url": "//cdn.7tv.app/emote/user_emote_1",
            "files": [
              {
                "name": "1x.webp",
                "format": "WEBP",
                "width": 32,
                "height": 32
              }
            ]
          }
        }
      }
    ]
  }
}
```

### WebSocket Events

**Endpoint**: `ws://localhost:9303`

**Subscribe to Channel Updates**:
```json
{
  "op": 35,
  "d": {
    "type": "emote_set.update",
    "condition": {
      "object_id": "12345"
    }
  }
}
```

**Subscription Succeeded**:
```json
{
  "event": "pusher_internal:subscription_succeeded",
  "channel": "chatrooms.12345.v2"
}
```

## FFZ API Reference

### Global Emotes

**Endpoint**: `GET /v1/set/global`

**Response**:
```json
{
  "sets": {
    "33": {
      "emoticons": [
        {
          "id": 8,
          "name": "PogChamp",
          "urls": {
            "1": "//cdn.frankerfacez.com/emoticon/8/1",
            "2": "//cdn.frankerfacez.com/emoticon/8/2",
            "4": "//cdn.frankerfacez.com/emoticon/8/4"
          },
          "width": 30,
          "height": 30,
          "animated": false,
          "modifier": false
        }
      ]
    }
  }
}
```

### Room Emotes

**Endpoint**: `GET /v1/room/id/{channelId}`

**Parameters**:
- `channelId`: Channel ID (numeric or username)

**Response**:
```json
{
  "sets": {
    "user_xqc": {
      "emoticons": [
        {
          "id": 2000,
          "name": "xqcEmote1",
          "urls": {
            "1": "//cdn.frankerfacez.com/emoticon/2000/1",
            "2": "//cdn.frankerfacez.com/emoticon/2000/2",
            "4": "//cdn.frankerfacez.com/emoticon/2000/4"
          },
          "width": 28,
          "height": 28,
          "animated": false,
          "modifier": false
        }
      ]
    }
  }
}
```

## Testing with curl

### BTTV Tests

```bash
# Global emotes
curl http://localhost:9300/3/cached/emotes/global | jq

# Channel emotes
curl http://localhost:9300/3/cached/users/twitch/xqc | jq

# Status
curl http://localhost:9300/status | jq
```

### 7TV Tests

```bash
# Global emotes
curl http://localhost:9301/v3/emote-sets/global | jq

# User emotes (requires numeric ID)
curl http://localhost:9301/v3/users/twitch/12345 | jq

# Status
curl http://localhost:9301/status | jq
```

### FFZ Tests

```bash
# Global emotes
curl http://localhost:9302/v1/set/global | jq

# Room emotes
curl http://localhost:9302/v1/room/id/xqc | jq

# Status
curl http://localhost:9302/status | jq
```

## Environment Variables for Qt Application

When testing with the Qt application, set:

```bash
export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"
```

## Running Integration Tests

### With Docker

```bash
cd /path/to/stream-chat-qt/mock-servers

# Start all mock servers
docker-compose up -d

# Run integration tests
export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"

cd /path/to/build
ctest -R "test_emote_providers" --output-on-failure

# Stop servers
docker-compose down
```

### Locally Without Docker

```bash
cd /path/to/stream-chat-qt/mock-servers

npm install
npm --prefix mock-emote-apis install
npm run start:emote-apis

# In another terminal, run tests
export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"

cd /path/to/build
QT_QPA_PLATFORM=offscreen ctest -R "test_emote_providers" --output-on-failure
```

## Implementation Details

### BTTV Server

- **Language**: TypeScript/Node.js
- **Framework**: Express.js
- **Storage**: In-memory (fixtures)
- **Features**:
  - Static global emote list
  - Channel-specific emotes by userId
  - Status endpoint for monitoring
  - CORS enabled for browser testing

### 7TV Server

- **Language**: TypeScript/Node.js
- **Framework**: Express.js + ws (WebSocket)
- **HTTP Port**: 9301
- **WebSocket Port**: 9303
- **Features**:
  - Global and user-specific emotes
  - WebSocket support for live updates
  - Emote subscription management
  - Simulated socket IDs for client tracking

### FFZ Server

- **Language**: TypeScript/Node.js
- **Framework**: Express.js
- **Storage**: In-memory (fixtures)
- **Features**:
  - Global and room-specific emotes
  - URL construction following FFZ CDN pattern
  - Animated and static emoticon support
  - Modifier flags for zero-width emotes

## Data Fixtures

All servers use hardcoded fixture data organized by test scenario:

| Scenario | BTTV | 7TV | FFZ |
|----------|------|-----|-----|
| Global emotes | 5 emotes | 2 emotes | 2 emote sets |
| Default channel | 1 emote | 1 emote | 1 emoticon |
| Channel: xqc | 2 emotes | 1 emote | 1 emoticon |
| Channel: shroud | 1 emote | - | - |

Custom fixtures can be added by modifying the respective server source files in `mock-servers/mock-emote-apis/src/index.ts`.

## Troubleshooting

### Port already in use

```bash
# Find process on port
lsof -i :9300

# Kill process
kill -9 <PID>

# Or restart Docker
docker-compose restart mock-emote-apis
```

### Emotes not loading in Qt app

1. **Verify servers are running**:
   ```bash
   curl http://localhost:9300/status
   curl http://localhost:9301/status
   curl http://localhost:9302/status
   ```

2. **Check environment variables**:
   ```bash
   echo $STREAMCHAT_BTTV_API_URL
   echo $STREAMCHAT_7TV_API_URL
   echo $STREAMCHAT_FFZ_API_URL
   ```

3. **Verify network connectivity**:
   ```bash
   telnet localhost 9300
   telnet localhost 9301
   telnet localhost 9302
   ```

4. **Check application logs** for network errors

### WebSocket connection issues (7TV)

- Ensure `STREAMCHAT_7TV_WS_URL` is set correctly
- Verify port 9303 is accessible
- Check for firewall blocking WebSocket connections
- Use browser DevTools to inspect WebSocket frames

## Future Enhancements

- [ ] Dynamic fixture generation
- [ ] Fixture file loading from JSON
- [ ] Performance metrics tracking
- [ ] Event replay/recording
- [ ] Multi-client stress testing
- [ ] Real Twitch API responses caching
