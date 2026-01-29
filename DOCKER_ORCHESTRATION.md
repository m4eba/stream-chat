# Phase 10 - Docker Orchestration

Complete guide for running stream-chat-qt tests in Docker containers.

## Overview

Phase 10 implements a fully containerized test environment with:
- **Test Runner Container** - Complete build environment with all Qt6 dependencies
- **Mock Server Containers** - Twitch IRC, Kick Pusher, BTTV, 7TV, FFZ
- **Docker Compose Orchestration** - Automated container management
- **Health Checks** - Service availability verification
- **Volume Mounting** - Test results and build artifacts
- **Network Isolation** - Internal bridge network for inter-service communication

## Architecture

### Containers

```
┌─────────────────────────────────────────────────────────┐
│                     Docker Bridge Network                │
│                  (stream-chat-testing)                   │
├──────────────────┬──────────────────┬──────────────────┤
│                  │                  │                  │
│  mock-twitch-irc │ mock-kick-pusher │ mock-emote-apis  │
│  (ports 9001,    │ (ports 9002,     │ (ports 9300-     │
│   9100)          │  9101)           │  9303)           │
│                  │                  │                  │
└────────┬─────────┴────────┬─────────┴────────┬─────────┘
         │                  │                  │
         └──────────────────┴──────────────────┘
                    │
              ┌─────▼──────┐
              │ test-runner│
              │  (Qt6, C++)│
              │  /workspace│
              └────────────┘
```

### Port Mapping

| Service | Container Port | Host Port | Purpose |
|---------|---|---|---|
| Twitch IRC | 9001 | 9001 | WebSocket IRC |
| Twitch API | 9100 | 9100 | Injection API |
| Kick Pusher | 9002 | 9002 | WebSocket Pusher |
| Kick API | 9101 | 9101 | Injection API |
| BTTV API | 9300 | 9300 | Emote provider |
| 7TV HTTP | 9301 | 9301 | Emote provider |
| FFZ API | 9302 | 9302 | Emote provider |
| 7TV WS | 9303 | 9303 | WebSocket events |

### Network

- **Bridge Network**: `stream-chat-testing` (172.28.0.0/16)
- **Container DNS**: Containers can resolve each other by service name
- **External Access**: Only exposed ports (9001-9303) accessible from host

## Files

### Docker Configuration

- **`Dockerfile.test`** - Test runner container with all Qt6 and build dependencies
- **`docker-compose.test.yml`** - Full orchestration with all services and health checks
- **`docker-test.sh`** - Management script for starting/stopping services and running tests
- **`mock-servers/docker-compose.yml`** - Original mock servers configuration

### Documentation

- **`DOCKER_ORCHESTRATION.md`** - This file
- **`mock-servers/README.md`** - Mock servers reference
- **`TESTING_INFRASTRUCTURE.md`** - Overall testing overview

## Quick Start

### Prerequisites

- Docker (>= 20.10)
- docker-compose (>= 1.29)
- ~3GB disk space for images
- ~2GB RAM

### Installation

#### Install Docker on Ubuntu

```bash
# Install Docker
curl -fsSL https://get.docker.com -o get-docker.sh
sudo sh get-docker.sh
sudo usermod -aG docker $USER

# Install docker-compose
sudo curl -L "https://github.com/docker/compose/releases/latest/download/docker-compose-$(uname -s)-$(uname -m)" -o /usr/local/bin/docker-compose
sudo chmod +x /usr/local/bin/docker-compose

# Verify installation
docker --version
docker-compose --version
```

### Build and Run Tests

```bash
cd /path/to/stream-chat-qt

# Method 1: Using helper script (recommended)
./docker-test.sh build      # Build images
./docker-test.sh start      # Start services
./docker-test.sh test       # Run all tests
./docker-test.sh stop       # Stop services

# Method 2: Using docker-compose directly
docker-compose -f docker-compose.test.yml up -d
docker-compose -f docker-compose.test.yml run test-runner
docker-compose -f docker-compose.test.yml down
```

## Usage

### Helper Script (`docker-test.sh`)

The main interface for managing tests:

```bash
# Start services only
./docker-test.sh start

# Stop services
./docker-test.sh stop

# Restart services
./docker-test.sh restart

# Build Docker images
./docker-test.sh build

# Run all tests (starts services, runs tests, keeps services running)
./docker-test.sh test

# Run tests matching pattern
./docker-test.sh test "test_chat"

# Run specific test category
./docker-test.sh unit         # Unit tests only
./docker-test.sh integration  # Integration tests only
./docker-test.sh ui           # GUI tests only
./docker-test.sh e2e          # E2E tests only

# View logs
./docker-test.sh logs                    # test-runner logs
./docker-test.sh logs mock-twitch-irc   # Twitch IRC logs
./docker-test.sh logs mock-kick-pusher  # Kick Pusher logs
./docker-test.sh logs mock-emote-apis   # Emote APIs logs

# Check service status
./docker-test.sh status

# Interactive shell access
./docker-test.sh shell

# Clean up all containers and volumes
./docker-test.sh clean
```

### Direct Docker Compose Usage

For more control, use docker-compose directly:

```bash
# Start services in background
docker-compose -f docker-compose.test.yml up -d

# Check service status
docker-compose -f docker-compose.test.yml ps

# View logs
docker-compose -f docker-compose.test.yml logs -f [service]

# Run tests
docker-compose -f docker-compose.test.yml run test-runner \
    bash -c "cd /workspace/build && ctest --output-on-failure"

# Run specific tests
docker-compose -f docker-compose.test.yml run test-runner \
    bash -c "cd /workspace/build && ctest -R 'test_chat' --output-on-failure"

# Interactive shell
docker-compose -f docker-compose.test.yml run --rm test-runner bash

# Stop services
docker-compose -f docker-compose.test.yml down

# Clean up (remove volumes)
docker-compose -f docker-compose.test.yml down -v
```

## Environment Variables

### In Test Runner

Automatically set from docker-compose.test.yml:

```
# Chat Servers (internal Docker network)
STREAMCHAT_TWITCH_IRC_URL=ws://mock-twitch-irc:9001
STREAMCHAT_KICK_WS_URL=ws://mock-kick-pusher:9002

# Emote APIs
STREAMCHAT_BTTV_API_URL=http://mock-emote-apis:9300/3
STREAMCHAT_7TV_API_URL=http://mock-emote-apis:9301/v3
STREAMCHAT_7TV_WS_URL=ws://mock-emote-apis:9303
STREAMCHAT_FFZ_API_URL=http://mock-emote-apis:9302/v1

# Qt Configuration
QT_QPA_PLATFORM=offscreen
```

### Customization

Override in docker-compose or when running:

```bash
# Via environment file
export STREAMCHAT_TWITCH_IRC_URL="ws://custom-host:9001"
./docker-test.sh test

# Via command line
docker-compose -f docker-compose.test.yml run \
    -e STREAMCHAT_TWITCH_IRC_URL=ws://custom:9001 \
    test-runner
```

## Service Health Checks

All services include health checks:

```bash
# Check service health
docker-compose -f docker-compose.test.yml ps

# Shows status like:
# NAME                        STATUS
# stream-chat-test-twitch-irc healthy (or starting/unhealthy)
# stream-chat-test-kick-pusher healthy
# stream-chat-test-emote-apis healthy
```

### Health Check Details

- **Twitch IRC**: HTTP GET to `http://localhost:9100/status`
- **Kick Pusher**: HTTP GET to `http://localhost:9101/status`
- **Emote APIs**: HTTP GET to `http://localhost:9300/3/cached/emotes/global`
- **Retry Policy**: Up to 3 retries, 10s intervals, 5s timeout

## Troubleshooting

### Port Already in Use

```bash
# Find process using port
lsof -i :9001

# Kill process
kill -9 <PID>

# Or use a different port mapping in docker-compose.test.yml
```

### Service Fails to Start

```bash
# View detailed logs
docker-compose -f docker-compose.test.yml logs mock-twitch-irc

# Rebuild images
docker-compose -f docker-compose.test.yml build --no-cache

# Restart services
docker-compose -f docker-compose.test.yml restart
```

### Tests Can't Connect to Mock Servers

```bash
# Verify containers are running
docker ps | grep stream-chat-test

# Check network connectivity
docker-compose -f docker-compose.test.yml exec test-runner \
    ping mock-twitch-irc

# View test-runner logs
docker-compose -f docker-compose.test.yml logs test-runner
```

### Out of Disk Space

```bash
# Clean up Docker resources
docker system prune

# Remove unused images
docker image prune -a

# Remove dangling volumes
docker volume prune
```

### Build Issues

```bash
# Clean rebuild
docker-compose -f docker-compose.test.yml down -v
docker-compose -f docker-compose.test.yml build --no-cache
```

## Performance Tips

### Build Caching

First build takes ~10-15 minutes:
- Qt6 installation (~2-3 GB)
- CMake configuration
- Test compilation

Subsequent builds: ~1-2 minutes (layer caching)

### Optimize for CI/CD

```bash
# Use multi-stage builds (in CI)
docker build --target test-runner -f Dockerfile.test -t stream-chat-qt-tests .

# Pre-build and cache layers
docker build --cache-from stream-chat-qt-tests -f Dockerfile.test .
```

### Resource Limits

Set resource limits in docker-compose.test.yml:

```yaml
test-runner:
  deploy:
    resources:
      limits:
        cpus: '2'
        memory: 2G
      reservations:
        cpus: '1'
        memory: 1G
```

## CI/CD Integration

### GitHub Actions Example

```yaml
name: Tests (Docker)

on: [push, pull_request]

jobs:
  test:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v3
        with:
          submodules: recursive

      - name: Run tests in Docker
        run: |
          ./docker-test.sh build
          ./docker-test.sh start
          ./docker-test.sh test
          ./docker-test.sh clean

      - name: Upload test results
        if: always()
        uses: actions/upload-artifact@v3
        with:
          name: test-results
          path: build/test-results/
```

### GitLab CI Example

```yaml
test:
  image: ubuntu:22.04
  services:
    - docker:dind
  script:
    - apt-get update && apt-get install -y docker-compose
    - ./docker-test.sh build
    - ./docker-test.sh start
    - ./docker-test.sh test
  after_script:
    - ./docker-test.sh clean
  artifacts:
    paths:
      - build/test-results/
```

## Advanced Usage

### Running Tests in Parallel

```bash
# Build all containers in parallel
docker-compose -f docker-compose.test.yml build --parallel

# Run tests with multiple workers
docker-compose -f docker-compose.test.yml run test-runner \
    bash -c "cd /workspace/build && ctest -j4 --output-on-failure"
```

### Persistent Test Container

Keep container running for multiple test runs:

```bash
# Start services
docker-compose -f docker-compose.test.yml up -d

# Run tests multiple times
docker-compose -f docker-compose.test.yml run test-runner ctest
docker-compose -f docker-compose.test.yml run test-runner ctest -R "test_chat"

# Stop when done
docker-compose -f docker-compose.test.yml down
```

### Inject Messages During Testing

```bash
# While test-runner is running
docker-compose -f docker-compose.test.yml exec mock-twitch-irc \
    curl -X POST http://localhost:9100/inject/message \
    -H "Content-Type: application/json" \
    -d '{"channel": "test", "username": "user", "message": "Hello"}'
```

## Monitoring

### Real-time Log Streaming

```bash
# Watch test-runner output
docker-compose -f docker-compose.test.yml logs -f test-runner

# Watch all services
docker-compose -f docker-compose.test.yml logs -f

# Watch specific service
docker-compose -f docker-compose.test.yml logs -f mock-twitch-irc
```

### Resource Usage

```bash
# Monitor container resource usage
docker stats stream-chat-test-runner

# Detailed container info
docker inspect stream-chat-test-runner
```

## Best Practices

1. **Always clean up**: Use `./docker-test.sh clean` after testing
2. **Rebuild periodically**: Keep images up-to-date with `build --no-cache`
3. **Check logs first**: Always check logs for errors: `logs [service]`
4. **Use health checks**: Verify services are ready before running tests
5. **Isolate environments**: Each test run uses fresh container instances
6. **Volume management**: Mount volumes for test results and artifacts
7. **Network isolation**: Services only see each other internally

## Statistics

### Build Time

| Stage | Time |
|-------|------|
| Image build (first) | ~15 min |
| Image build (cached) | ~2 min |
| Container startup | ~10 sec |
| Service startup | ~20 sec |
| Unit tests | ~5 sec |
| Integration tests | ~30 sec |
| GUI tests | ~15 sec |
| E2E tests | ~20 sec |
| **Total** | **~40 sec** |

### Resource Usage

| Component | Disk | RAM |
|-----------|------|-----|
| Test runner image | 2.5 GB | 500 MB |
| Mock servers | 300 MB | 100 MB |
| **Total** | **2.8 GB** | **600 MB** |

## Next Steps

- **Phase 11**: GitHub Actions CI/CD integration for automated testing on push/PR
- Advanced monitoring with Prometheus and Grafana
- Test result visualization and reporting
- Performance benchmarking

## References

- [Docker Documentation](https://docs.docker.com/)
- [Docker Compose Reference](https://docs.docker.com/compose/compose-file/)
- [Docker Best Practices](https://docs.docker.com/develop/dev-best-practices/)
- [Qt Testing Framework](https://doc.qt.io/qt-6/qtest.html)

---

For questions or issues, refer to:
- `TESTING_INFRASTRUCTURE.md` - Overall testing overview
- `mock-servers/README.md` - Mock servers documentation
- `tests/INTEGRATION_TESTS.md` - Integration test reference
- `tests/GUI_TESTS.md` - GUI test reference
