#!/bin/bash
#
# StreamChat Android Build Script
#
# Prerequisites:
#   1. Android SDK with NDK installed
#   2. Qt 6.2+ for Android installed
#   3. Environment variables set (see below)
#
# Required environment variables:
#   ANDROID_SDK_ROOT - Path to Android SDK
#   ANDROID_NDK      - Path to Android NDK (usually $ANDROID_SDK_ROOT/ndk/<version>)
#   QT_ANDROID       - Path to Qt Android installation (e.g., ~/Qt/6.6.0/android_arm64_v8a)

set -e

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m'

# Script directory
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_DIR/build-android"

# Parse arguments
ABI="${1:-arm64-v8a}"
BUILD_TYPE="${2:-Release}"

echo -e "${GREEN}StreamChat Android Build${NC}"
echo "  ABI: $ABI"
echo "  Build Type: $BUILD_TYPE"
echo ""

# Check prerequisites
check_env() {
    local var_name=$1
    local var_value="${!var_name}"
    if [[ -z "$var_value" ]]; then
        echo -e "${RED}Error: $var_name is not set${NC}"
        echo "Please set $var_name environment variable"
        return 1
    fi
    if [[ ! -d "$var_value" ]]; then
        echo -e "${RED}Error: $var_name path does not exist: $var_value${NC}"
        return 1
    fi
    echo -e "${GREEN}✓${NC} $var_name: $var_value"
    return 0
}

echo "Checking prerequisites..."
PREREQ_OK=true
check_env "ANDROID_SDK_ROOT" || PREREQ_OK=false
check_env "ANDROID_NDK" || PREREQ_OK=false
check_env "QT_ANDROID" || PREREQ_OK=false

if [[ "$PREREQ_OK" != "true" ]]; then
    echo ""
    echo -e "${YELLOW}Setup Instructions:${NC}"
    echo ""
    echo "1. Install Android SDK with Android Studio or command line tools:"
    echo "   https://developer.android.com/studio"
    echo ""
    echo "2. Install NDK via SDK Manager:"
    echo "   sdkmanager 'ndk;25.2.9519653'"
    echo ""
    echo "3. Install Qt for Android:"
    echo "   - Use Qt Online Installer"
    echo "   - Select Qt 6.6+ with Android component"
    echo ""
    echo "4. Set environment variables in ~/.bashrc:"
    echo "   export ANDROID_SDK_ROOT=~/Android/Sdk"
    echo "   export ANDROID_NDK=\$ANDROID_SDK_ROOT/ndk/25.2.9519653"
    echo "   export QT_ANDROID=~/Qt/6.6.0/android_arm64_v8a"
    echo ""
    exit 1
fi

# Find toolchain file
NDK_TOOLCHAIN="$ANDROID_NDK/build/cmake/android.toolchain.cmake"
if [[ ! -f "$NDK_TOOLCHAIN" ]]; then
    echo -e "${RED}Error: NDK toolchain not found: $NDK_TOOLCHAIN${NC}"
    exit 1
fi
echo -e "${GREEN}✓${NC} NDK Toolchain: $NDK_TOOLCHAIN"

# Find Qt cmake
QT_CMAKE="$QT_ANDROID/lib/cmake/Qt6"
if [[ ! -d "$QT_CMAKE" ]]; then
    echo -e "${RED}Error: Qt cmake not found: $QT_CMAKE${NC}"
    exit 1
fi
echo -e "${GREEN}✓${NC} Qt cmake: $QT_CMAKE"

echo ""
echo "Creating build directory: $BUILD_DIR"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

# Configure
echo ""
echo "Configuring..."
cmake "$PROJECT_DIR" \
    -DCMAKE_TOOLCHAIN_FILE="$NDK_TOOLCHAIN" \
    -DCMAKE_PREFIX_PATH="$QT_ANDROID" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DANDROID_ABI="$ABI" \
    -DANDROID_PLATFORM=android-26 \
    -DANDROID_STL=c++_shared \
    -DQT_HOST_PATH="$(dirname "$QT_ANDROID")/gcc_64" \
    -G Ninja

# Build
echo ""
echo "Building..."
ninja -j$(nproc)

# Package APK
echo ""
echo "Packaging APK..."
if [[ -f "$BUILD_DIR/android-build/build.gradle" ]]; then
    cd "$BUILD_DIR/android-build"
    ./gradlew assembleRelease
    APK_PATH="$BUILD_DIR/android-build/build/outputs/apk/release/android-build-release-unsigned.apk"
    if [[ -f "$APK_PATH" ]]; then
        echo -e "${GREEN}APK built successfully: $APK_PATH${NC}"
    fi
fi

echo ""
echo -e "${GREEN}Build complete!${NC}"
echo ""
echo "To install on connected device:"
echo "  adb install $BUILD_DIR/android-build/*.apk"
