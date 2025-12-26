#!/bin/bash
set -e

EXTENSION_UUID="intel-gpu@local.test"
INSTALL_DIR="$HOME/.local/share/gnome-shell/extensions/$EXTENSION_UUID"

echo "Installing GNOME Shell extension..."

# Create directory
mkdir -p "$INSTALL_DIR"

# Copy extension files
cp src/extension/extension.js "$INSTALL_DIR/"
cp src/extension/metadata.json "$INSTALL_DIR/"
cp src/extension/stylesheet.css "$INSTALL_DIR/"

echo "✓ Extension files copied to $INSTALL_DIR"
echo ""
echo "Next steps:"
echo "1. Log out and log back in (or press Alt+F2, type 'r', Enter on X11)"
echo "2. Enable extension: gnome-extensions enable $EXTENSION_UUID"
