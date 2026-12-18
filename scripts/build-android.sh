#!/usr/bin/env bash
# Build and package Android with Qt's toolchain and deployment targets.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
ABI="${1:-arm64-v8a}"
BUILD_TYPE="${2:-Release}"
BUILD_DIR="${BUILD_DIR:-$PROJECT_DIR/build-android-$ABI}"
ANDROID_NDK_ROOT="${ANDROID_NDK_ROOT:-${ANDROID_NDK:-}}"

case "$ABI" in
    arm64-v8a|armeabi-v7a|x86|x86_64) ;;
    *) echo "Unsupported Android ABI: $ABI" >&2; exit 1 ;;
esac
case "$BUILD_TYPE" in
    Debug|Release|RelWithDebInfo) ;;
    *) echo "Unsupported build type: $BUILD_TYPE" >&2; exit 1 ;;
esac

: "${ANDROID_SDK_ROOT:?Set ANDROID_SDK_ROOT to your Android SDK}"
: "${ANDROID_NDK_ROOT:?Set ANDROID_NDK_ROOT or ANDROID_NDK to your Android NDK}"
: "${QT_ANDROID:?Set QT_ANDROID to your Qt Android kit}"
: "${ANDROID_OPENSSL_ROOT:?Set ANDROID_OPENSSL_ROOT to the ABI-specific OpenSSL 3 library directory}"
QT_HOST_PATH="${QT_HOST_PATH:-$(dirname "$QT_ANDROID")/gcc_64}"
for directory in "$ANDROID_SDK_ROOT" "$ANDROID_NDK_ROOT" "$QT_ANDROID" "$QT_HOST_PATH" "$ANDROID_OPENSSL_ROOT"; do
    if [[ ! -d "$directory" ]]; then
        echo "Missing build prerequisite directory: $directory" >&2
        exit 1
    fi
done
if [[ ! -x "$QT_ANDROID/bin/qt-cmake" ]]; then
    echo "Cannot execute $QT_ANDROID/bin/qt-cmake" >&2
    exit 1
fi

if [[ -z "${STREAMCHAT_PROXY_URL:-}" ]]; then
    echo "STREAMCHAT_PROXY_URL is not set: login, Twitch emotes and badges will not work on a phone" >&2
fi

"$QT_ANDROID/bin/qt-cmake" -S "$PROJECT_DIR" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DANDROID_ABI="$ABI" \
    -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
    -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" \
    -DQT_HOST_PATH="$QT_HOST_PATH" \
    -DANDROID_OPENSSL_ROOT="$ANDROID_OPENSSL_ROOT" \
    -DSTREAMCHAT_PROXY_URL="${STREAMCHAT_PROXY_URL:-}"
cmake --build "$BUILD_DIR" --target apk --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
printf 'APK outputs:\n'
find "$BUILD_DIR/android-build" -type f -name '*.apk' -print
