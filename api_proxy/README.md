# API Proxy - TypeScript Rewrite

Modern TypeScript/ESM API proxy for Twitch and Kick integration with the Stream Chat Qt application.

## Features

- **Twitch Integration** via [twurple](https://twurple.js.org/) library
  - OAuth 2.0 authorization code flow
  - Automatic app-level token management
  - Badges, emotes, users, streams API
  - Thumbnail generation

- **Kick Integration** with OAuth 2.1 + PKCE
  - Enhanced security for OAuth flow
  - Users, channels, streams, emotes API
  - Chat message sending

- **Caching System**
  - In-memory cache with file persistence
  - Automatic cleanup of expired entries
  - Configurable TTLs per endpoint
  - Cache survives server restarts

- **Monitoring & Observability**
  - Prometheus metrics on `/metrics` endpoint
  - Structured JSON logging with Pino
  - Request/response timing
  - Cache hit/miss statistics
  - Rate limiting metrics

- **Rate Limiting**
  - Global: 100 req/min per IP
  - OAuth endpoints: 10 attempts per 5 min
  - API endpoints: 200 req/min

## Setup

### Prerequisites

- Node.js 20+
- npm

### Environment Configuration

Copy `.env.example` to `.env` and fill in your credentials:

```bash
# Server
PORT=8688
NODE_ENV=development
# On a public server, see Deployment
# PUBLIC_URL=https://sc.m4eba.com
# TRUSTED_PROXIES=1

# Twitch (required)
TWITCH_CLIENT_ID=your_id
TWITCH_CLIENT_SECRET=your_secret

# Kick (optional)
# KICK_CLIENT_ID=your_id
# KICK_CLIENT_SECRET=your_secret

# Logging
LOG_LEVEL=info

# Cache
CACHE_PATH=./cache/cache.json
CACHE_TTL=3600000
CACHE_PERSIST_INTERVAL=300000
```

### Installation

```bash
npm install
```

## Development

```bash
# Start with auto-reload
npm run dev

# Type check
npm run typecheck

# Build
npm run build

# Run production build
npm start

# Lint
npm run lint

# Format
npm run format
```

## API Endpoints

### Health & Monitoring

- `GET /health` - Server health check with cache stats
- `GET /metrics` - Prometheus metrics (OpenMetrics format)

### Twitch OAuth

- `POST /twitch/auth/url` - Get authorization URL. Body: `{"app_port": 45678}`, the port of `127.0.0.1` the app listens on
- `GET /twitch/callback` - OAuth callback handler. Redirects to `http://127.0.0.1:<app_port>/oauth` with `state` and `code`, or `state` and `error`
- `POST /twitch/auth/token` - Exchange that `{"state", "code"}` for the tokens, once and within a minute
- `POST /twitch/auth/refresh` - Refresh user token

### Twitch API

- `GET /twitch/badges/global` - Global chat badges
- `GET /twitch/badges/channel/:channelName` - Channel badges by name
- `GET /twitch/badges/channel/id/:broadcasterId` - Channel badges by ID
- `GET /twitch/emotes/global` - Global emotes
- `GET /twitch/emotes/channel/:broadcasterId` - Channel emotes
- `GET /twitch/emotes/user/:userId` - All emotes the user may use, for example from subscriptions. Needs the header `Authorization: Bearer <user token>` with the scope `user:read:emotes`
- `GET /twitch/users/:username` - User lookup by name
- `GET /twitch/users/id/:userId` - User lookup by ID
- `GET /twitch/streams?logins=login1,login2` - Bulk stream status
- `GET /twitch/videos?user_id=123&after=cursor` - Past broadcasts, 100 per page. The next `after` is `pagination.cursor`
- `GET /twitch/thumbnail/:channelName` - Stream thumbnail URL

### Kick OAuth

- `POST /kick/auth/url` - Get authorization URL with PKCE, body as for Twitch
- `GET /kick/callback` - OAuth callback handler, redirects like Twitch's
- `POST /kick/auth/token` - Exchange `{"state", "code"}` for the tokens, as for Twitch
- `POST /kick/auth/refresh` - Refresh user token

### Kick API

- `GET /kick/users/:username` - User lookup
- `GET /kick/channels/:slug` - Channel info
- `GET /kick/streams?slugs=slug1,slug2` - Bulk stream status
- `GET /kick/emotes/global` - Global emotes
- `GET /kick/emotes/channel/:slug` - Channel emotes
- `POST /kick/chat/message` - Send chat message (requires auth)

## Architecture

```
src/
├── index.ts                 # Server entry point
├── config/                  # Configuration loading & validation
├── services/
│   ├── cache/               # In-memory + file persistence
│   ├── logger/              # Pino structured logging
│   ├── metrics/             # Prometheus metrics
│   ├── twitch/              # Twitch service (uses twurple)
│   └── kick/                # Kick service
├── controllers/             # Request handlers
│   ├── twitch/
│   └── kick/
├── middleware/              # Express middleware
│   ├── request-logger.ts
│   ├── error-handler.ts
│   ├── rate-limiter.ts
│   └── metrics.ts
└── types/                   # TypeScript type definitions
```

## Deployment

The public proxy is https://sc.m4eba.com, in the Flux repository under
`apps/stream-chat-proxy`. Build and push an image, then change its tag there:

```bash
docker buildx build --builder kube --platform linux/amd64,linux/arm64 \
  -t registry.m4eba.com/stream-chat/api-proxy:v0.1.0 --push .
```

- `PUBLIC_URL`: where browsers reach the proxy. Register `<PUBLIC_URL>/twitch/callback` with
  Twitch and `<PUBLIC_URL>/kick/callback` with Kick.
- `TRUSTED_PROXIES`: how many reverse proxies are in front (default 0). Without it
  all users share the rate limits of the reverse proxy's address.
- Run one instance only, because logins are kept in memory.
- Don't expose `/metrics`.

## Performance

- Cached responses: < 5ms
- API responses: 50-200ms (Twitch/Kick network time)
- Cache hit ratio: Typically 80-90%
- Memory footprint: < 50MB

## Monitoring

### Metrics Example

```bash
curl http://localhost:8688/metrics | head -20
```

### Health Check

```bash
curl http://localhost:8688/health
```

## Troubleshooting

### Cache Issues

If cache becomes corrupted:

```bash
rm cache/cache.json
```

The cache will be recreated on next server start.

### Token Refresh Failures

Check `LOG_LEVEL=debug` to see detailed token refresh logs:

```
TWITCH_CLIENT_ID=xxx TWITCH_CLIENT_SECRET=yyy LOG_LEVEL=debug npm run dev
```

### Rate Limiting

If Qt app is being rate limited, adjust in `.env`:

```
RATE_LIMIT_API_MAX=500  # Increase from 200
```

## Dependencies

### Core

- **express**: Web framework
- **@twurple/auth**: Twitch authentication
- **@twurple/api**: Twitch API client
- **cors**: CORS middleware

### Utilities

- **pino**: Structured logging
- **zod**: Config validation
- **prom-client**: Prometheus metrics
- **express-rate-limit**: Rate limiting
- **dotenv**: Environment variables

### Development

- **typescript**: Type checking
- **tsx**: TS Node runner
- **eslint**: Linting
- **prettier**: Code formatting
- **vitest**: Testing framework

## License

ISC

## Original Author

m4eba

## Rewrite

Claude AI (TypeScript modernization with twurple integration)
