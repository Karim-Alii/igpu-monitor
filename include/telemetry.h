#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdint.h>

#define SHM_NAME "/igpu_telemetry"
#define TELEMETRY_VERSION 3  // Incremented for MHz tracking

typedef struct {
    uint32_t version;      // Offset 0
    uint32_t sequence;     // Offset 4
    uint32_t render_util;  // Offset 8
    uint32_t blitter_util; // Offset 12
    uint32_t video_util;   // Offset 16
    uint32_t gpu_mhz;      // Offset 20 [NEW]
    uint32_t cpu_mhz;      // Offset 24 [NEW]
    uint32_t gpu_mw;       // Offset 28 (Shifted)
    uint32_t pkg_mw;       // Offset 32 (Shifted)
    uint32_t padding_small;// Offset 36
    uint64_t timestamp;    // Offset 40 (Shifted)
    uint8_t  padding[16];  // Maintains 64-byte total size
} igpu_telemetry_t;

#endif