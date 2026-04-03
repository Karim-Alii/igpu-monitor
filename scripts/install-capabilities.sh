#!/bin/bash
set -e

# Path detection logic
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BINARY_PATH="$PROJECT_ROOT/cmake-build-debug/igpu-collector"

if [ -f "$BINARY_PATH" ]; then
    echo "Applying cap_perfmon to $BINARY_PATH..."
    sudo setcap cap_perfmon=ep "$BINARY_PATH"
    echo "✓ Permissions granted for local IDE development."
else
    echo "Error: Binary not found at $BINARY_PATH."
    echo "Please build the project in CLion first."
    exit 1
fi