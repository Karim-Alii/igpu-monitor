#!/bin/bash
set -e

# Path to the binary in your build folder
BINARY_PATH="cmake-build-debug/igpu-collector"

if [ -f "$BINARY_PATH" ]; then
    echo "Applying cap_perfmon to $BINARY_PATH..."
    sudo setcap cap_perfmon=ep "$BINARY_PATH"
    echo "✓ Permissions granted. You can now run the collector from your IDE."
else
    echo "Error: Binary not found at $BINARY_PATH. Build the project first."
    exit 1
fi