#!/bin/bash
# Patch qmldir files to remove 'prefer' directive that causes issues on Android
# The 'prefer' directive points to embedded Qt resources that aren't accessible

ANDROID_BUILD_DIR="$1"
BUNDLE_DIR="$ANDROID_BUILD_DIR/assets/android_rcc_bundle/qml"

if [ -d "$BUNDLE_DIR" ]; then
    echo "Patching qmldir files in $BUNDLE_DIR"
    find "$BUNDLE_DIR" -name "qmldir" -exec sed -i '/^prefer /d' {} \;
    echo "Done patching qmldir files"
else
    echo "Bundle directory not found: $BUNDLE_DIR"
fi
