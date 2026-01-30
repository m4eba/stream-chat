#!/bin/bash

# Test Setup Helper for Stream-Chat-Qt Mock Servers
# Usage: ./test-setup.sh [start|stop|status|inject-message]

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TWITCH_API="http://localhost:9100"
KICK_API="http://localhost:9101"

# Color output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo_info() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

echo_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

echo_warn() {
    echo -e "${YELLOW}[WARN]${NC} $1"
}

start_servers() {
    echo_info "Starting mock servers..."
    cd "$SCRIPT_DIR"
    docker-compose up -d

    # Wait for servers to be ready
    echo_info "Waiting for servers to be ready..."
    sleep 2

    # Test connectivity
    if curl -s http://localhost:9100/status > /dev/null; then
        echo_info "Twitch IRC server is ready on port 9001 (API: 9100)"
    else
        echo_error "Twitch IRC server failed to start"
        return 1
    fi

    if curl -s http://localhost:9101/status > /dev/null; then
        echo_info "Kick Pusher server is ready on port 9002 (API: 9101)"
    else
        echo_error "Kick Pusher server failed to start"
        return 1
    fi

    echo ""
    echo_info "Environment variables for testing:"
    cat << 'EOF'
export STREAMCHAT_TWITCH_IRC_URL="ws://localhost:9001"
export STREAMCHAT_KICK_WS_URL="ws://localhost:9002"
export STREAMCHAT_API_PROXY_URL="http://localhost:8688"
EOF
}

stop_servers() {
    echo_info "Stopping mock servers..."
    cd "$SCRIPT_DIR"
    docker-compose down
    echo_info "Mock servers stopped"
}

status_servers() {
    echo_info "Server Status:"
    echo ""

    if curl -s "$TWITCH_API/status" > /dev/null; then
        STATUS=$(curl -s "$TWITCH_API/status")
        echo "Twitch IRC Server:"
        echo "$STATUS" | jq '.'
    else
        echo_warn "Twitch IRC server not responding"
    fi

    echo ""

    if curl -s "$KICK_API/status" > /dev/null; then
        STATUS=$(curl -s "$KICK_API/status")
        echo "Kick Pusher Server:"
        echo "$STATUS" | jq '.'
    else
        echo_warn "Kick Pusher server not responding"
    fi
}

inject_twitch_message() {
    local channel=${1:-xqc}
    local username=${2:-testuser}
    local message=${3:-Hello from test!}

    echo_info "Injecting Twitch message to #$channel"
    echo "  Username: $username"
    echo "  Message: $message"

    RESPONSE=$(curl -s -X POST "$TWITCH_API/inject/message" \
        -H "Content-Type: application/json" \
        -d "{
            \"channel\": \"$channel\",
            \"username\": \"$username\",
            \"message\": \"$message\",
            \"badges\": [\"moderator/1\"],
            \"color\": \"#FF0000\"
        }")

    echo "$RESPONSE" | jq '.'
}

inject_kick_message() {
    local chatroom=${1:-12345}
    local username=${2:-testuser}
    local message=${3:-Hello from test!}

    echo_info "Injecting Kick message to chatroom $chatroom"
    echo "  Username: $username"
    echo "  Message: $message"

    RESPONSE=$(curl -s -X POST "$KICK_API/inject/message" \
        -H "Content-Type: application/json" \
        -d "{
            \"chatroomId\": \"$chatroom\",
            \"username\": \"$username\",
            \"message\": \"$message\",
            \"sender\": {
                \"id\": 1,
                \"slug\": \"$username\",
                \"identity\": {
                    \"color\": \"#FF0000\",
                    \"badges\": []
                }
            }
        }")

    echo "$RESPONSE" | jq '.'
}

validate_servers() {
    echo_info "Validating mock servers..."
    "$SCRIPT_DIR/validate-servers.sh"
    return $?
}

run_tests() {
    echo_info "Building Qt application with test mode enabled..."

    # Assuming build directory exists
    if [ ! -d "$(dirname "$SCRIPT_DIR")/build" ]; then
        echo_error "Build directory not found. Build the application first."
        return 1
    fi

    echo_info "Running tests..."
    cd "$(dirname "$SCRIPT_DIR")/build"

    export STREAMCHAT_TWITCH_IRC_URL="ws://localhost:9001"
    export STREAMCHAT_KICK_WS_URL="ws://localhost:9002"
    export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
    export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
    export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
    export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"

    QT_QPA_PLATFORM=offscreen ctest --output-on-failure -R integration
}

case "${1:-help}" in
    start)
        start_servers
        ;;
    stop)
        stop_servers
        ;;
    status)
        status_servers
        ;;
    validate)
        validate_servers
        ;;
    restart)
        stop_servers
        sleep 1
        start_servers
        ;;
    inject-twitch)
        inject_twitch_message "${2:-xqc}" "${3:-testuser}" "${4:-Hello from test!}"
        ;;
    inject-kick)
        inject_kick_message "${2:-12345}" "${3:-testuser}" "${4:-Hello from test!}"
        ;;
    test)
        start_servers
        validate_servers || exit 1
        run_tests
        TEST_RESULT=$?
        stop_servers
        exit $TEST_RESULT
        ;;
    *)
        cat << 'EOF'
Stream-Chat-Qt Mock Server Test Helper

Usage: ./test-setup.sh [COMMAND] [OPTIONS]

Commands:
    start              Start all mock servers
    stop               Stop all mock servers
    restart            Restart all mock servers
    status             Show server status
    validate           Validate all servers are running and responding
    inject-twitch      Inject a message into Twitch IRC
                       Usage: inject-twitch [channel] [username] [message]
                       Example: inject-twitch xqc testuser "Hello!"
    inject-kick        Inject a message into Kick Pusher
                       Usage: inject-kick [chatroomId] [username] [message]
                       Example: inject-kick 12345 testuser "Hello!"
    test               Start servers, validate, run integration tests, stop servers
    help               Show this help message

Examples:
    ./test-setup.sh start
    ./test-setup.sh status
    ./test-setup.sh inject-twitch xqc testuser "Hello Kappa"
    ./test-setup.sh inject-kick 12345 testuser "Hello!"
    ./test-setup.sh test

Prerequisites:
    - Docker and docker-compose
    - curl and jq (for status and injection commands)
    - Qt 6 development tools (for running tests)
EOF
        exit 0
        ;;
esac
