#define _GNU_SOURCE
#include "pmu.h"
#include <stdio.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include <linux/perf_event.h>
#include <time.h>

// FIXED: Updated Frequency config to 0x100000 based on your sysfs output
// Configs: Render(0x0), Blitter(0x1000), Video(0x2000), Actual Frequency(0x100000)
static const unsigned long i915_configs[] = { 0x0, 0x1000, 0x2000, 0x100000 };

static int get_pmu_type(void) {
    FILE *f = fopen("/sys/bus/event_source/devices/i915/type", "r");
    if (!f) return -1;
    int type;
    if (fscanf(f, "%d", &type) != 1) type = -1;
    fclose(f);
    return type;
}

uint32_t pmu_get_cpu_mhz(void) {
    uint32_t khz = 0;
    FILE *f = fopen("/sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq", "r");
    if (f) {
        if (fscanf(f, "%u", &khz) != 1) khz = 0;
        fclose(f);
    }
    return khz / 1000;
}

int pmu_init(pmu_session_t *session) {
    int type = get_pmu_type();
    if (type < 0) return -1;

    session->group_fd = -1;
    struct perf_event_attr attr = {
        .type = (uint32_t)type,
        .size = sizeof(attr),
        .read_format = PERF_FORMAT_GROUP | PERF_FORMAT_ID,
        .disabled = 1,
        .exclude_idle = 0 // Required to see sub-100MHz frequencies in RC6 sleep
    };

    for (int i = 0; i < 4; i++) {
        attr.config = i915_configs[i];
        int fd = (int)syscall(SYS_perf_event_open, &attr, -1, 0, session->group_fd, 0);

        if (fd < 0) {
            fprintf(stderr, "PMU Error: Failed to open event 0x%lx\n", i915_configs[i]);
            return -1; // Fail fast if the hardware rejects a config
        }

        if (session->group_fd == -1) session->group_fd = fd;
        session->fds[i] = fd;
    }

    ioctl(session->group_fd, PERF_EVENT_IOC_ENABLE, PERF_IOC_FLAG_GROUP);

    // Initial read to prime deltas
    struct { uint64_t nr; struct { uint64_t val; uint64_t id; } v[4]; } res;
    if (read(session->group_fd, &res, sizeof(res)) == sizeof(res)) {
        for (int i = 0; i < 4; i++) session->last_counts[i] = res.v[i].val;
    }

    clock_gettime(CLOCK_MONOTONIC, &session->last_time);
    return 0;
}

int pmu_read(pmu_session_t *session, uint32_t utils[3], uint32_t *mhz, double *dt_sec) {
    struct { uint64_t nr; struct { uint64_t val; uint64_t id; } v[4]; } res;

    // Read the group of 4 hardware counters
    if (read(session->group_fd, &res, sizeof(res)) != sizeof(res)) return -1;

    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    long dt_ns = (now.tv_sec - session->last_time.tv_sec) * 1000000000L + (now.tv_nsec - session->last_time.tv_nsec);
    if (dt_ns <= 0) return -1;

    *dt_sec = (double)dt_ns / 1e9; // Interval duration in seconds

    // 1. Calculate Engine Utilizations (Render, Blitter, Video)
    for (int i = 0; i < 3; i++) {
        uint64_t delta = (res.v[i].val >= session->last_counts[i]) ? (res.v[i].val - session->last_counts[i]) : 0;
        utils[i] = (uint32_t)((delta * 100) / (uint64_t)dt_ns);
        if (utils[i] > 100) utils[i] = 100;
        session->last_counts[i] = res.v[i].val;
    }

    // 2. FIXED: Calculate Frequency Delta
    // The counter is cumulative; Freq = (Delta_Counter) / (Delta_Time_Seconds)
    uint64_t f_delta = (res.v[3].val >= session->last_counts[3]) ? (res.v[3].val - session->last_counts[3]) : 0;

    // Avoid division by zero and cast to MHz
    if (*dt_sec > 0) {
        *mhz = (uint32_t)((double)f_delta / (*dt_sec));
    } else {
        *mhz = 0;
    }

    session->last_counts[3] = res.v[3].val; // Store for the next 1-second sample
    session->last_time = now;

    return 0;
}