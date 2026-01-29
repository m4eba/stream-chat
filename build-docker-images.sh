#!/bin/bash

# Docker Image Build and Push Script
# Builds test runner and mock server images
# Usage: ./build-docker-images.sh [--registry <url>] [--push] [--tag <tag>]

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REGISTRY=""
PUSH=false
TAG="latest"
IMAGE_NAME="stream-chat-qt"

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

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

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        --registry)
            REGISTRY="$2"
            shift 2
            ;;
        --push)
            PUSH=true
            shift
            ;;
        --tag)
            TAG="$2"
            shift 2
            ;;
        --help)
            cat <<EOF
Docker Image Build and Push Script

Usage: $(basename "$0") [options]

Options:
  --registry <url>  Docker registry URL (e.g., docker.io/username)
  --push            Push images to registry after building
  --tag <tag>       Image tag (default: latest)
  --help            Show this help message

Examples:
  # Build images locally
  $(basename "$0")

  # Build and tag with version
  $(basename "$0") --tag v1.0.0

  # Build and push to registry
  $(basename "$0") --registry docker.io/username --push --tag v1.0.0

EOF
            exit 0
            ;;
        *)
            print_error "Unknown option: $1"
            exit 1
            ;;
    esac
done

# Validate registry URL if pushing
if [ "$PUSH" = true ] && [ -z "$REGISTRY" ]; then
    print_error "Registry URL required when using --push"
    echo "Usage: $(basename "$0") --registry <url> --push"
    exit 1
fi

print_header "Docker Image Build"

cd "$SCRIPT_DIR"

# Build test runner image
print_info "Building test-runner image..."
docker build \
    -f Dockerfile.test \
    -t "${IMAGE_NAME}-test-runner:${TAG}" \
    -t "${IMAGE_NAME}-test-runner:latest" \
    --build-arg BUILDKIT_INLINE_CACHE=1 \
    .

if [ $? -eq 0 ]; then
    print_success "test-runner image built successfully"
else
    print_error "Failed to build test-runner image"
    exit 1
fi

# Build mock servers
print_info "Building mock server images..."

cd "${SCRIPT_DIR}/mock-servers"

# Twitch IRC
print_info "Building mock-twitch-irc image..."
docker build \
    -f mock-twitch-irc/Dockerfile \
    -t "${IMAGE_NAME}-mock-twitch-irc:${TAG}" \
    -t "${IMAGE_NAME}-mock-twitch-irc:latest" \
    .

if [ $? -eq 0 ]; then
    print_success "mock-twitch-irc image built successfully"
else
    print_error "Failed to build mock-twitch-irc image"
    exit 1
fi

# Kick Pusher
print_info "Building mock-kick-pusher image..."
docker build \
    -f mock-kick-pusher/Dockerfile \
    -t "${IMAGE_NAME}-mock-kick-pusher:${TAG}" \
    -t "${IMAGE_NAME}-mock-kick-pusher:latest" \
    .

if [ $? -eq 0 ]; then
    print_success "mock-kick-pusher image built successfully"
else
    print_error "Failed to build mock-kick-pusher image"
    exit 1
fi

# Emote APIs
print_info "Building mock-emote-apis image..."
docker build \
    -f mock-emote-apis/Dockerfile \
    -t "${IMAGE_NAME}-mock-emote-apis:${TAG}" \
    -t "${IMAGE_NAME}-mock-emote-apis:latest" \
    .

if [ $? -eq 0 ]; then
    print_success "mock-emote-apis image built successfully"
else
    print_error "Failed to build mock-emote-apis image"
    exit 1
fi

# List built images
print_header "Built Images"
docker images | grep "${IMAGE_NAME}"

# Push if requested
if [ "$PUSH" = true ]; then
    print_header "Pushing images to registry"

    images=(
        "${IMAGE_NAME}-test-runner"
        "${IMAGE_NAME}-mock-twitch-irc"
        "${IMAGE_NAME}-mock-kick-pusher"
        "${IMAGE_NAME}-mock-emote-apis"
    )

    for image in "${images[@]}"; do
        local_image="${image}:${TAG}"
        remote_image="${REGISTRY}/${image}:${TAG}"

        print_info "Tagging ${local_image} as ${remote_image}..."
        docker tag "${local_image}" "${remote_image}"

        print_info "Pushing ${remote_image}..."
        if docker push "${remote_image}"; then
            print_success "Pushed ${remote_image}"
        else
            print_error "Failed to push ${remote_image}"
            exit 1
        fi
    done

    print_header "Registry Push Complete"
    echo -e "${GREEN}All images pushed to ${REGISTRY}${NC}"
fi

print_header "Summary"
echo -e "${GREEN}Build completed successfully!${NC}"
echo ""
echo "Images built:"
echo "  - ${IMAGE_NAME}-test-runner:${TAG}"
echo "  - ${IMAGE_NAME}-mock-twitch-irc:${TAG}"
echo "  - ${IMAGE_NAME}-mock-kick-pusher:${TAG}"
echo "  - ${IMAGE_NAME}-mock-emote-apis:${TAG}"
echo ""

if [ "$PUSH" = true ]; then
    echo "Registry: ${REGISTRY}"
    echo ""
    echo "To use in docker-compose:"
    echo "  - Update image references in docker-compose.test.yml"
    echo "  - Replace 'build:' with 'image: ${REGISTRY}/${IMAGE_NAME}-<service>:${TAG}'"
fi

echo ""
print_success "Done!"
