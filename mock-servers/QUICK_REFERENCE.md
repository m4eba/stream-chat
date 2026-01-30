# Mock Servers Quick Reference

Fast lookup for common operations.

## Server Ports

```
Twitch IRC:  ws://localhost:9001  (HTTP API: :9100)
Kick Pusher: ws://localhost:9002  (HTTP API: :9101)
BTTV API:    http://localhost:9300
7TV API:     http://localhost:9301 (WS: :9303)
FFZ API:     http://localhost:9302
```

## Docker Commands

```bash
# Start all servers
docker-compose up -d

# Stop all servers
docker-compose down

# View logs
docker-compose logs -f

# Rebuild images
docker-compose build --no-cache

# Run specific service
docker-compose up -d mock-bttv
```

## Environment Variables (Test Mode)

```bash
export STREAMCHAT_TWITCH_IRC_URL="ws://localhost:9001"
export STREAMCHAT_KICK_WS_URL="ws://localhost:9002"
export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"
```

## Common curl Commands

### Twitch IRC

```bash
# Get status
curl http://localhost:9100/status | jq

# Inject message
curl -X POST http://localhost:9100/inject/message \
  -H "Content-Type: application/json" \
  -d '{"channel":"xqc","username":"user","message":"Hello"}'

# Inject subscription
curl -X POST http://localhost:9100/inject/sub \
  -H "Content-Type: application/json" \
  -d '{"channel":"xqc","username":"user","subType":"tier1"}'
```

### Kick Pusher

```bash
# Get status
curl http://localhost:9101/status | jq

# Inject message
curl -X POST http://localhost:9101/inject/message \
  -H "Content-Type: application/json" \
  -d '{"chatroomId":"12345","username":"user","message":"Hello"}'

# Inject subscription
curl -X POST http://localhost:9101/inject/sub \
  -H "Content-Type: application/json" \
  -d '{"chatroomId":"12345","username":"user","months":1}'
```

### BTTV

```bash
# Global emotes
curl http://localhost:9300/3/cached/emotes/global | jq

# Channel emotes
curl http://localhost:9300/3/cached/users/twitch/xqc | jq
```

### 7TV

```bash
# Global emotes
curl http://localhost:9301/v3/emote-sets/global | jq

# User emotes
curl http://localhost:9301/v3/users/twitch/12345 | jq
```

### FFZ

```bash
# Global emotes
curl http://localhost:9302/v1/set/global | jq

# Room emotes
curl http://localhost:9302/v1/room/id/xqc | jq
```

## Validation

```bash
# Check all servers responding
./validate-servers.sh

# Quick health check
curl http://localhost:9100/status \
  && curl http://localhost:9101/status \
  && curl http://localhost:9300/status \
  && curl http://localhost:9301/status \
  && curl http://localhost:9302/status
```

## Test Helper Script

```bash
# Start servers
./test-setup.sh start

# Stop servers
./test-setup.sh stop

# Check status
./test-setup.sh status

# Validate
./test-setup.sh validate

# Inject message
./test-setup.sh inject-twitch xqc testuser "Hello"
./test-setup.sh inject-kick 12345 testuser "Hello"

# Run full test cycle
./test-setup.sh test
```

## Building & Testing

```bash
# Configure with test mode
cmake -B build -DBUILD_TESTING=ON -DENABLE_TEST_MODE=ON

# Build
cmake --build build

# Run tests
cd build && ctest

# Run specific test
ctest -R test_emote_providers --output-on-failure
```

## Debugging

### Server won't start

```bash
# Check if ports are in use
lsof -i :9001
lsof -i :9100

# Kill process
kill -9 <PID>

# Or restart docker
docker-compose restart
```

### Tests can't reach servers

```bash
# Check server is running
docker-compose ps

# Test connectivity
curl http://localhost:9100/status
telnet localhost 9001

# Check environment variables
echo $STREAMCHAT_TWITCH_IRC_URL
```

### WebSocket connection issues

```bash
# Test 7TV WebSocket
curl -i -N -H "Connection: Upgrade" \
  -H "Upgrade: websocket" \
  http://localhost:9303

# Check if server is listening
netstat -an | grep 9303
lsof -i :9303
```

## File Locations

```
mock-servers/
├── docker-compose.yml              # Start all servers
├── test-setup.sh                   # Helper commands
├── validate-servers.sh             # Check servers
├── README.md                        # Chat servers docs
├── EMOTE_APIS.md                   # Emote API reference
├── QUICK_REFERENCE.md              # This file
├── mock-twitch-irc/                # Twitch IRC server
├── mock-kick-pusher/               # Kick Pusher server
└── mock-emote-apis/                # BTTV, 7TV, FFZ servers
```

## Fixture Data

### Test Channels

| Channel | BTTV | 7TV | FFZ |
|---------|------|-----|-----|
| xqc | XQcOW, xqcK | xqcL | xqcEmote1 |
| shroud | shroudView | - | - |
| 12345 | - | userEmote1 | - |

### Global Emotes

- **BTTV**: catJAM, pepeD, Pog, KEKW, monkaS
- **7TV**: BANGER, BOOBA
- **FFZ**: PogChamp, FFZ

## Tips

1. **Use jq for pretty JSON**: `curl http://localhost:9300/... | jq`
2. **Tail logs while testing**: `docker-compose logs -f`
3. **Set env vars in .bashrc**: Add export lines to shell config
4. **Create aliases**: `alias mock-status="./test-setup.sh status"`
5. **Run tests without servers stopping**: `docker-compose up` (no -d flag)

## More Info

- Chat servers: `README.md`
- Emote APIs: `EMOTE_APIS.md`
- Full infrastructure: `/TESTING_INFRASTRUCTURE.md`
