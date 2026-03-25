#!/bin/bash
set -e

echo "Installing igpu-collector daemon..."

# Build if needed
if [ ! -f "cmake-build-debug/src/collector/igpu-collector" ]; then
    echo "Building project..."
    cmake -B cmake-build-debug -S .
    cmake --build cmake-build-debug --clean-first
fi

# --- Update this section in your script ---

# Stop the service if it's already running to release the file lock
echo "Stopping existing daemon..."
sudo systemctl stop igpu-monitor.service || true

# Install binary
echo "Copying new binary..."
sudo cp cmake-build-debug/src/collector/igpu-collector /usr/local/bin/
sudo chmod 755 /usr/local/bin/igpu-collector

# Set capabilities (Crucial for perf_event access)
sudo setcap cap_perfmon=ep /usr/local/bin/igpu-collector
# Install systemd service
sudo cp systemd/igpu-monitor.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable igpu-monitor.service
sudo systemctl start igpu-monitor.service

echo "✓ Daemon installed and started"
systemctl status igpu-monitor.service --no-pager
