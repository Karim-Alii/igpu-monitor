#!/bin/bash
set -e

# Path detection using absolute project root
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

echo "🚀 Starting Production Deployment of igpu-monitor daemon..."

# 1. Navigate to root and build
cd "$PROJECT_ROOT"
echo "Building modular project..."
cmake -B cmake-build-debug -S .
cmake --build cmake-build-debug --clean-first

# 2. Stop existing service to release file locks
echo "Stopping existing service..."
sudo systemctl stop igpu-monitor.service || true

# 3. Install the binary to system path
echo "Installing binary to /usr/local/bin/..."
sudo cp cmake-build-debug/igpu-collector /usr/local/bin/
sudo chmod 755 /usr/local/bin/igpu-collector

# 4. Apply Linux Capabilities (The 'Superpowers')
# Allows the daemon to read PMU counters without running as root
echo "Applying cap_perfmon permissions..."
sudo setcap cap_perfmon=ep /usr/local/bin/igpu-collector

# 5. Install and refresh Systemd configuration
echo "Configuring systemd service..."
sudo cp systemd/igpu-monitor.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable igpu-monitor.service
sudo systemctl start igpu-monitor.service

echo "✓ Deployment Successful."
systemctl status igpu-monitor.service --no-pager