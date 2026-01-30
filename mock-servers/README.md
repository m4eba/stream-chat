# Mock Chat Servers for Stream-Chat-Qt Testing

Simulated chat platforms and emote providers for testing without real network connections.

## Architecture

### Chat Servers

#### Twitch IRC Server (Port 9001)
- **WebSocket Server**: `ws://localhost:9001`
- **Injection API**: `http://localhost:9100`
- **Protocol**: IRC with Twitch extensions (tags, capabilities)

#### Kick Pusher Server (Port 9002)
- **WebSocket Server**: `ws://localhost:9002`
- **Injection API**: `http://localhost:9101`
- **Protocol**: Pusher JSON events

### Emote Provider Servers

#### BTTV API (Port 9300)
- **HTTP Server**: `http://localhost:9300`
- **Endpoints**:
  - `GET /3/cached/emotes/global` - Global emotes
  - `GET /3/cached/users/twitch/{userId}` - Channel-specific emotes
- **API Format**: JSON with emote metadata (id, code, imageType, animated)

#### 7TV API (Port 9301 + WebSocket 9303)
- **HTTP Server**: `http://localhost:9301`
- **WebSocket**: `ws://localhost:9303`
- **Endpoints**:
  - `GET /v3/emote-sets/global` - Global emotes
  - `GET /v3/users/twitch/{userId}` - User-specific emotes
- **WebSocket Events**: Emote set updates, subscriptions

#### FFZ API (Port 9302)
- **HTTP Server**: `http://localhost:9302`
- **Endpoints**:
  - `GET /v1/set/global` - Global emotes
  - `GET /v1/room/id/{channelId}` - Room-specific emotes
- **API Format**: JSON with emoticon metadata (id, name, urls, dimensions)

## Quick Start

### Using Docker

```bash
# Start all mock servers
docker-compose up -d

# Check status
curl http://localhost:9100/status
curl http://localhost:9101/status

# Stop servers
docker-compose down
```

### Running Locally (Node.js)

```bash
# Install dependencies
npm install
npm --prefix mock-twitch-irc install
npm --prefix mock-kick-pusher install

# Start Twitch IRC
npm run start:twitch

# Start Kick Pusher (in another terminal)
npm run start:kick
```

## Injection API Examples

### Twitch IRC Message Injection

```bash
curl -X POST http://localhost:9100/inject/message \
  -H "Content-Type: application/json" \
  -d '{
    "channel": "xqc",
    "username": "testuser",
    "message": "Hello Kappa",
    "badges": ["moderator/1", "vip/1"],
    "color": "#FF0000",
    "emotes": [{"id": "25", "start": 6, "end": 10}]
  }'
```

### Twitch IRC Subscription Injection

```bash
curl -X POST http://localhost:9100/inject/sub \
  -H "Content-Type: application/json" \
  -d '{
    "channel": "xqc",
    "username": "newsubscriber",
    "subType": "tier2",
    "duration": 1
  }'
```

### Twitch IRC Timeout Injection

```bash
curl -X POST http://localhost:9100/inject/timeout \
  -H "Content-Type: application/json" \
  -d '{
    "channel": "xqc",
    "username": "banneduser",
    "duration": 300
  }'
```

### Kick Pusher Message Injection

```bash
curl -X POST http://localhost:9101/inject/message \
  -H "Content-Type: application/json" \
  -d '{
    "chatroomId": "12345",
    "username": "testuser",
    "message": "Hello!",
    "sender": {
      "id": 1,
      "slug": "testuser",
      "identity": {
        "color": "#FF0000",
        "badges": ["moderator"]
      }
    }
  }'
```

### Kick Pusher Subscription Injection

```bash
curl -X POST http://localhost:9101/inject/sub \
  -H "Content-Type: application/json" \
  -d '{
    "chatroomId": "12345",
    "username": "newsubscriber",
    "months": 3
  }'
```

### Kick Pusher Ban Injection

```bash
curl -X POST http://localhost:9101/inject/ban \
  -H "Content-Type: application/json" \
  -d '{
    "chatroomId": "12345",
    "username": "banneduser",
    "reason": "Spam"
  }'
```

## Environment Variables

When running the stream-chat-qt application in test mode, set these environment variables:

```bash
# Chat Servers
export STREAMCHAT_TWITCH_IRC_URL="ws://localhost:9001"
export STREAMCHAT_KICK_WS_URL="ws://localhost:9002"

# Emote Provider APIs
export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"

# Optional: API Proxy (if implementing)
export STREAMCHAT_API_PROXY_URL="http://localhost:8688"
```

## IRC Protocol Support

The mock Twitch IRC server supports:
- `CAP` - Capability negotiation
- `PASS` - OAuth token authentication
- `NICK` - Username specification
- `JOIN` - Channel subscription
- `PRIVMSG` - Chat messages (with tags)
- `PING` / `PONG` - Keep-alive
- `USERNOTICE` - Subscriptions, raids, resubs
- `CLEARCHAT` - Timeouts and bans

### Example IRC Session

```
CAP REQ :twitch.tv/membership twitch.tv/tags twitch.tv/commands
:tmi.twitch.tv CAP * ACK :twitch.tv/membership twitch.tv/tags twitch.tv/commands

PASS oauth:token123
NICK testuser

:tmi.twitch.tv 001 testuser :Welcome to Twitch IRC

JOIN #xqc
:testuser!testuser@testuser.tmi.twitch.tv JOIN #xqc

@badges=... :otheruser!otheruser@otheruser.tmi.twitch.tv PRIVMSG #xqc :Hello world

PING :tmi.twitch.tv
PONG :tmi.twitch.tv
```

## Pusher Protocol Support

The mock Kick Pusher server supports:
- `pusher:subscribe` - Subscribe to channel
- `pusher:unsubscribe` - Unsubscribe from channel
- `App\Events\ChatMessageEvent` - Chat messages
- `App\Events\SubscriptionEvent` - New subscriptions
- `App\Events\BanEvent` - User bans

### Example Pusher Session

```json
// Connection established
{
  "event": "pusher:connection_established",
  "data": "{\"socket_id\": \"123.456\", \"activity_timeout\": 120}"
}

// Subscribe to channel
{"event": "pusher:subscribe", "data": "{\"channel\": \"chatrooms.12345.v2\"}"}

// Subscription succeeded
{
  "event": "pusher_internal:subscription_succeeded",
  "channel": "chatrooms.12345.v2"
}

// Message event
{
  "event": "App\\Events\\ChatMessageEvent",
  "channel": "chatrooms.12345.v2",
  "data": "{\"id\": \"msg123\", \"content\": \"Hello!\", \"sender\": {...}}"
}
```

## Emote API Examples

### BTTV Global Emotes

```bash
curl http://localhost:9300/3/cached/emotes/global | jq
```

Response:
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

### BTTV Channel Emotes

```bash
curl http://localhost:9300/3/cached/users/twitch/xqc | jq
```

### 7TV Global Emotes

```bash
curl http://localhost:9301/v3/emote-sets/global | jq '.emotes[0]'
```

Response includes emote data with host information:
```json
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
        }
      ]
    }
  }
}
```

### 7TV User Emotes

```bash
curl http://localhost:9301/v3/users/twitch/12345 | jq
```

### FFZ Global Emotes

```bash
curl http://localhost:9302/v1/set/global | jq '.sets["33"].emoticons[0]'
```

Response:
```json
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
```

### FFZ Room Emotes

```bash
curl http://localhost:9302/v1/room/id/xqc | jq
```

## Testing Integration

### With Qt Tests

Set environment variables before running tests:

```bash
export STREAMCHAT_TWITCH_IRC_URL="ws://localhost:9001"
export STREAMCHAT_KICK_WS_URL="ws://localhost:9002"

# Start mock servers
docker-compose up -d

# Run tests
cd /path/to/build
ctest --output-on-failure -R integration

# Stop mock servers
docker-compose down
```

### Manual Testing

1. Start mock servers: `docker-compose up`
2. Run stream-chat-qt with test environment variables set
3. Connect to channels (e.g., "xqc" for Twitch)
4. Use injection API to send test messages
5. Verify messages appear in the application

## Troubleshooting

### Port already in use

```bash
# Find and kill process on port 9001
lsof -i :9001
kill -9 <PID>

# Or use docker-compose
docker-compose down
```

### Cannot connect to mock servers

1. Check servers are running: `docker-compose ps`
2. Check logs: `docker-compose logs -f mock-twitch-irc`
3. Verify environment variables are set correctly
4. Check firewall rules allow local connections

### IRC connection fails

- Verify `STREAMCHAT_TWITCH_IRC_URL=ws://localhost:9001`
- Check authentication (PASS command with oauth token)
- Verify NICK command is sent after PASS

### Pusher connection fails

- Verify `STREAMCHAT_KICK_WS_URL=ws://localhost:9002`
- Check subscription to correct channel format: `chatrooms.{chatroomId}.v2`
- Verify JSON parsing in client code
