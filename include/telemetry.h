#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdint.h>

#define SHM_NAME "/igpu_telemetry"
#define TELEMETRY_VERSION 1  // Increment this when adding Path A features

// Total size: 64 bytes (1 Cache Line)
typedef struct {
    uint32_t version;      // Must match TELEMETRY_VERSION
    uint32_t sequence;     // Seqlock: Odd while writing, Even when stable
    uint32_t render_util;
    uint32_t blitter_util;
    uint32_t video_util;
    uint32_t gpu_mw;
    uint32_t pkg_mw;
    uint32_t padding_small; // Alignment filler
    uint64_t timestamp;
    uint8_t  padding[24];  // Ensures exactly 64 bytes
} igpu_telemetry_t;

#endif