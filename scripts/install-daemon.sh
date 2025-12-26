#!/bin/bash
set -e

echo "Installing igpu-collector daemon..."

# Build if needed
if [ ! -f "cmake-build-debug/src/collector/igpu-collector" ]; then
    echo "Building project..."
    cmake -B cmake-build-debug -S .
    cmake --build cmake-build-debug
fi

# Install binary
sudo cp cmake-build-debug/src/collector/igpu-collector /usr/local/bin/
sudo chmod 755 /usr/local/bin/igpu-collector

# Set capabilities
sudo setcap cap_perfmon=ep /usr/local/bin/igpu-collector

# Install systemd service
sudo cp systemd/igpu-monitor.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable igpu-monitor.service
sudo systemctl start igpu-monitor.service

echo "✓ Daemon installed and started"
systemctl status igpu-monitor.service --no-pager
