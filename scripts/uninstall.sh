#!/bin/bash
set -e

# Path detection
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
EXTENSION_UUID="intel-gpu@local.test"

echo "Uninstalling igpu-monitor..."

# 1. Stop and remove the systemd service
echo "Removing systemd service..."
sudo systemctl stop igpu-monitor.service || true
sudo systemctl disable igpu-monitor.service || true
sudo rm -f /etc/systemd/system/igpu-monitor.service
sudo systemctl daemon-reload

# 2. Remove the binary
echo "Removing binary..."
sudo rm -f /usr/local/bin/igpu-collector

# 3. Remove the GNOME extension
echo "Removing GNOME extension..."
rm -rf "$HOME/.local/share/gnome-shell/extensions/$EXTENSION_UUID"

# 4. Clean up shared memory if it exists
echo "Cleaning up shared memory..."
sudo rm -f /dev/shm/igpu_telemetry || true

echo "✓ Uninstallation complete. Please restart GNOME to clear the top bar."