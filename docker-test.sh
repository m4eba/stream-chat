#!/bin/bash

# Docker Test Runner Script
# Manages the complete test environment with containers
# Usage: ./docker-test.sh [command] [options]

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
COMPOSE_FILE="${SCRIPT_DIR}/docker-compose.test.yml"
CONTAINERS=("stream-chat-test-twitch-irc" "stream-chat-test-kick-pusher" "stream-chat-test-emote-apis" "stream-chat-test-runner")

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Helper functions
print_header() {
    echo -e "${BLUE}=== $1 ===${NC}"
}

print_success() {
    echo -e "${GREEN}✓ $1${NC}"
}

print_error() {
    echo -e "${RED}✗ $1${NC}"
}

print_info() {
    echo -e "${YELLOW}→ $1${NC}"
}

# Check Docker installation
check_docker() {
    if ! command -v docker &> /dev/null; then
        print_error "Docker is not installed"
        exit 1
    fi

    if ! command -v docker-compose &> /dev/null; then
        print_error "docker-compose is not installed"
        exit 1
    fi

    print_success "Docker and docker-compose found"
}

# Start containers
start_services() {
    print_header "Starting test services"

    cd "${SCRIPT_DIR}"
    docker-compose -f "${COMPOSE_FILE}" up -d

    print_info "Waiting for services to be healthy..."
    sleep 5

    # Check health
    for container in "mock-twitch-irc" "mock-kick-pusher" "mock-emote-apis"; do
        if docker-compose -f "${COMPOSE_FILE}" ps | grep -q "$container"; then
            print_success "$container is running"
        else
            print_error "$container failed to start"
            docker-compose -f "${COMPOSE_FILE}" logs "$container"
            exit 1
        fi
    done
}

# Stop containers
stop_services() {
    print_header "Stopping test services"

    cd "${SCRIPT_DIR}"
    docker-compose -f "${COMPOSE_FILE}" down

    print_success "Services stopped"
}

# Run tests
run_tests() {
    local test_filter="${1:-}"

    print_header "Running tests"

    cd "${SCRIPT_DIR}"

    if [ -z "$test_filter" ]; then
        print_info "Running all tests..."
        docker-compose -f "${COMPOSE_FILE}" run --rm test-runner \
            bash -c "cd /workspace/build && ctest --output-on-failure --verbose"
    else
        print_info "Running tests matching: $test_filter"
        docker-compose -f "${COMPOSE_FILE}" run --rm test-runner \
            bash -c "cd /workspace/build && ctest -R '$test_filter' --output-on-failure --verbose"
    fi
}

# Run specific test category
run_test_category() {
    local category="$1"

    print_header "Running $category tests"

    cd "${SCRIPT_DIR}"
    docker-compose -f "${COMPOSE_FILE}" run --rm test-runner \
        bash -c "cd /workspace/build && ctest -R '^$category' --output-on-failure --verbose"
}

# View logs
view_logs() {
    local service="${1:-test-runner}"

    print_header "Logs for $service"
    cd "${SCRIPT_DIR}"
    docker-compose -f "${COMPOSE_FILE}" logs -f "$service"
}

# Build images
build_images() {
    print_header "Building Docker images"

    cd "${SCRIPT_DIR}"
    docker-compose -f "${COMPOSE_FILE}" build --no-cache

    print_success "Images built successfully"
}

# Status check
check_status() {
    print_header "Service status"

    cd "${SCRIPT_DIR}"
    docker-compose -f "${COMPOSE_FILE}" ps

    print_info "Testing connectivity..."

    # Test mock servers from host
    for port in 9001 9002 9300 9301 9302 9303; do
        if nc -z localhost "$port" 2>/dev/null; then
            print_success "Port $port is open"
        else
            print_error "Port $port is closed"
        fi
    done
}

# Clean up
cleanup() {
    print_header "Cleaning up"

    cd "${SCRIPT_DIR}"
    docker-compose -f "${COMPOSE_FILE}" down -v

    print_success "Cleanup complete"
}

# Shell access
shell_access() {
    print_header "Opening shell in test-runner"

    cd "${SCRIPT_DIR}"
    docker-compose -f "${COMPOSE_FILE}" run --rm test-runner bash
}

# Main command handler
main() {
    local command="${1:-help}"

    check_docker

    case "$command" in
        start)
            start_services
            ;;
        stop)
            stop_services
            ;;
        restart)
            stop_services
            start_services
            ;;
        build)
            build_images
            ;;
        test)
            start_services
            run_tests "$2"
            ;;
        unit)
            start_services
            run_test_category "unit"
            ;;
        integration)
            start_services
            run_test_category "integration"
            ;;
        ui)
            start_services
            run_test_category "ui"
            ;;
        e2e)
            start_services
            run_test_category "e2e"
            ;;
        logs)
            view_logs "${2:-test-runner}"
            ;;
        status)
            check_status
            ;;
        shell)
            shell_access
            ;;
        clean)
            cleanup
            ;;
        help)
            cat <<EOF
${BLUE}Stream-Chat-Qt Docker Test Runner${NC}

Usage: $(basename "$0") [command] [options]

Commands:
  start          Start all test services
  stop           Stop all test services
  restart        Restart all test services
  build          Build Docker images
  test [filter]  Run all tests (optionally filtered)
  unit           Run unit tests
  integration    Run integration tests
  ui             Run GUI tests
  e2e            Run end-to-end tests
  logs [service] View service logs
  status         Check service status
  shell          Open shell in test-runner
  clean          Remove all containers and volumes
  help           Show this help message

Examples:
  # Run all tests
  $(basename "$0") test

  # Run tests matching a pattern
  $(basename "$0") test "test_chat"

  # Run specific test category
  $(basename "$0") unit
  $(basename "$0") integration

  # Debug mode
  $(basename "$0") shell

Environment Variables:
  COMPOSE_FILE   Path to docker-compose file (default: docker-compose.test.yml)

EOF
            ;;
        *)
            print_error "Unknown command: $command"
            echo "Run '$(basename "$0") help' for usage information"
            exit 1
            ;;
    esac
}

# Run main function
main "$@"
