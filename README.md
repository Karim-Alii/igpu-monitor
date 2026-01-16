# Intel GPU Monitor for GNOME Shell 🖥️📊

![Screenshot](https://github.com/user-attachments/assets/05ad131b-331e-4dbb-8ab4-e0284409abfb)

**Real-time Intel iGPU monitoring** with **zero process spawn overhead**. Displays GPU utilization, video engine usage, and power consumption directly in your GNOME top bar.

## ✨ Features

- **3D Render Engine Utilization** (perf events)
- **Video Engine Usage** 
- **GPU Power Consumption** (RAPL)
- **CPU Package Power**
- **Low overhead C backend** (~200KB RAM, <1% CPU)
- **Native GNOME Shell extension**
- **Auto-starts on boot** (systemd service)


## 📋 Quick Install

```bash
# Clone and build
git clone https://github.com/yourusername/igpu-monitor.git
cd igpu-monitor

# Build C backend
gcc -o test/igpu-collector src/collector/igpu-collector.c -std=c99 -Wall

# Install everything
./scripts/install-daemon.sh
./scripts/install-extension.sh

# Enable extension (log out/in first)
gnome-extensions enable intel-gpu@local.test
```

## 🏗️ Architecture

[Intel i915 PMU] → [C Daemon] → [JSON] → [GNOME Extension]
     perf_event_open()           /tmp/igpu_monitor.json
Why C instead of shell scripts?

- **No process spawn overhead** : Single persistent process vs 300K spawns/day

- **Direct perf syscalls**: ~0.1µs reads vs 2ms process launches

- **Kernel optimized**: Uses i915 PMU events + RAPL power counters

## 🔧 Tested On
Ubuntu 24.04 LTS (GNOME 46)

Intel UHD Graphics 620 (Coffee Lake)

Kernel 6.8+ with i915 driver

## 🛠️ Future Plans
- **systemd socket activation** (zero-polling IPC)

- **Shared memory ring buffer**

- **Configuration file support**

- **Clickable popup with graphs**

- **Multi-GPU support**

## 📊 Performance
text
Memory: 176KB (resident)
CPU:    6ms (total since boot)
Wakeups: 1/sec (vs 300K/day with spawning)
## ⚙️ Manual Build
bash
# Prerequisites
```bash
sudo apt install build-essential libcap2-bin
```

# Build daemon
```bash
gcc -o igpu-collector src/collector/igpu-collector.c -std=c99 -Wall
sudo setcap cap_perfmon=ep igpu-collector
```

# Install systemd service
```bash
sudo cp systemd/igpu-monitor.service /etc/systemd/system/
sudo systemctl enable --now igpu-monitor.service
```
### 🎓 Credits
Built by karim-ali - Junior QA/Test Automation Engineer specializing in system performance optimization.

Deep dive into:

Linux perf_event_open() syscall

Intel i915 PMU events

RAPL power monitoring

systemd service architecture

GNOME Shell extension development

### 📝 License
MIT License - Free to use, modify, and distribute.

⭐ Star this repo if you found it useful!
🔔 Watch for updates (socket IPC, graphs, etc.)



