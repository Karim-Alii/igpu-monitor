#!/bin/bash
set -e

# Path detection
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

EXTENSION_UUID="intel-gpu@local.test"
INSTALL_DIR="$HOME/.local/share/gnome-shell/extensions/$EXTENSION_UUID"

echo "Installing GNOME Shell extension..."

# Create directory
mkdir -p "$INSTALL_DIR"

# Copy files using absolute project root
cp "$PROJECT_ROOT/src/extension/extension.js" "$INSTALL_DIR/"
cp "$PROJECT_ROOT/src/extension/metadata.json" "$INSTALL_DIR/"
cp "$PROJECT_ROOT/src/extension/stylesheet.css" "$INSTALL_DIR/"

echo "✓ Extension files copied to $INSTALL_DIR"
echo ""
echo "Next steps:"
echo "1. Restart GNOME (Alt+F2, type 'r', Enter on X11, or Log out/in)"
echo "2. Enable extension: gnome-extensions enable $EXTENSION_UUID"