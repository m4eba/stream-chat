#!/bin/bash

# Validation script for Stream-Chat-Qt Mock Servers
# Checks that all mock servers are running and responding correctly

set -e

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

echo_info() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

echo_success() {
    echo -e "${GREEN}[✓]${NC} $1"
}

echo_error() {
    echo -e "${RED}[✗]${NC} $1"
}

echo_warn() {
    echo -e "${YELLOW}[!]${NC} $1"
}

# Check if a port is responding
check_port() {
    local port=$1
    local name=$2
    local endpoint=${3:-/status}

    if timeout 2 bash -c "echo >/dev/tcp/127.0.0.1/$port" 2>/dev/null; then
        if curl -s "http://localhost:$port$endpoint" > /dev/null 2>&1; then
            echo_success "$name server responding on port $port"
            return 0
        else
            echo_error "$name server on port $port not responding to requests"
            return 1
        fi
    else
        echo_error "$name server not reachable on port $port"
        return 1
    fi
}

# Check WebSocket port
check_websocket() {
    local port=$1
    local name=$2

    # Simple check: try to connect and receive data
    if timeout 2 bash -c "echo '' | nc -w 1 127.0.0.1 $port" 2>/dev/null; then
        echo_success "$name WebSocket server responding on port $port"
        return 0
    else
        echo_warn "$name WebSocket server may not be responding on port $port"
        return 1
    fi
}

# Check Twitch IRC WebSocket
check_twitch_irc() {
    local port=9001
    if timeout 2 bash -c "echo '' | nc -w 1 127.0.0.1 $port" 2>/dev/null; then
        echo_success "Twitch IRC WebSocket responding on port $port"
        return 0
    else
        echo_error "Twitch IRC WebSocket not responding on port $port"
        return 1
    fi
}

# Check Kick Pusher WebSocket
check_kick_pusher() {
    local port=9002
    if timeout 2 bash -c "echo '' | nc -w 1 127.0.0.1 $port" 2>/dev/null; then
        echo_success "Kick Pusher WebSocket responding on port $port"
        return 0
    else
        echo_error "Kick Pusher WebSocket not responding on port $port"
        return 1
    fi
}

# Get server status
get_status() {
    local port=$1
    echo_info "Getting server status for port $port..."
    curl -s "http://localhost:$port/status" | jq '.' 2>/dev/null || echo "No status data"
}

# Main validation
main() {
    echo ""
    echo_info "======================================"
    echo_info "Stream-Chat-Qt Mock Servers Validation"
    echo_info "======================================"
    echo ""

    local failures=0

    # Chat Servers
    echo_info "Checking Chat Servers..."
    check_twitch_irc || ((failures++))
    check_kick_pusher || ((failures++))
    check_port 9100 "Twitch IRC Injection API" "/status" || ((failures++))
    check_port 9101 "Kick Pusher Injection API" "/status" || ((failures++))
    echo ""

    # Emote Servers
    echo_info "Checking Emote Provider Servers..."
    check_port 9300 "BTTV API" "/status" || ((failures++))
    check_port 9301 "7TV HTTP API" "/status" || ((failures++))
    check_port 9302 "FFZ API" "/status" || ((failures++))
    check_websocket 9303 "7TV WebSocket" || ((failures++))
    echo ""

    # Summary
    if [ $failures -eq 0 ]; then
        echo_success "======================================"
        echo_success "All mock servers are operational!"
        echo_success "======================================"
        echo ""
        echo_info "Environment variables to use:"
        cat << 'EOF'
export STREAMCHAT_TWITCH_IRC_URL="ws://localhost:9001"
export STREAMCHAT_KICK_WS_URL="ws://localhost:9002"
export STREAMCHAT_BTTV_API_URL="http://localhost:9300/3"
export STREAMCHAT_7TV_API_URL="http://localhost:9301/v3"
export STREAMCHAT_7TV_WS_URL="ws://localhost:9303"
export STREAMCHAT_FFZ_API_URL="http://localhost:9302/v1"
EOF
        echo ""
        echo_info "Sample requests:"
        echo "  curl http://localhost:9100/status | jq"
        echo "  curl http://localhost:9300/3/cached/emotes/global | jq"
        echo "  curl http://localhost:9301/v3/emote-sets/global | jq"
        echo "  curl http://localhost:9302/v1/set/global | jq"
        echo ""
        return 0
    else
        echo_error "======================================"
        echo_error "Some servers are not responding!"
        echo_error "======================================"
        echo ""
        echo_warn "To start mock servers, run:"
        echo "  docker-compose up -d"
        echo ""
        echo_warn "Or locally:"
        echo "  npm install"
        echo "  npm run start"
        echo ""
        return 1
    fi
}

main "$@"
exit $?
