#define _GNU_SOURCE
#include "pmu.h"
#include <stdio.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include <linux/perf_event.h>

static const unsigned long i915_configs[] = { 0x0, 0x1000, 0x2000 };

static int get_pmu_type(void) {
    FILE *f = fopen("/sys/bus/event_source/devices/i915/type", "r");
    if (!f) return -1;
    int type;
    if (fscanf(f, "%d", &type) != 1) type = -1;
    fclose(f);
    return type;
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
        .exclude_idle = 1
    };

    for (int i = 0; i < 3; i++) {
        attr.config = i915_configs[i];
        int fd = (int)syscall(SYS_perf_event_open, &attr, -1, 0, session->group_fd, 0);
        if (fd < 0) return -1;
        if (i == 0) session->group_fd = fd;
        session->fds[i] = fd;
    }

    // NEW: Prime the counters so the first delta isn't 'Uptime'
    struct { uint64_t nr; struct { uint64_t val; uint64_t id; } v[3]; } res;
    ioctl(session->group_fd, PERF_EVENT_IOC_ENABLE, PERF_IOC_FLAG_GROUP);
    if (read(session->group_fd, &res, sizeof(res)) == sizeof(res)) {
        for (int i = 0; i < 3; i++) session->last_counts[i] = res.v[i].val;
    }

    clock_gettime(CLOCK_MONOTONIC, &session->last_time);
    return 0;
}

int pmu_read(pmu_session_t *session, uint32_t utils[3], double *dt_sec) {
    struct { uint64_t nr; struct { uint64_t val; uint64_t id; } v[3]; } res;
    if (read(session->group_fd, &res, sizeof(res)) != sizeof(res)) return -1;

    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    long dt_ns = (now.tv_sec - session->last_time.tv_sec) * 1000000000L + (now.tv_nsec - session->last_time.tv_nsec);
    if (dt_ns <= 0) return -1;

    *dt_sec = (double)dt_ns / 1e9;

    for (int i = 0; i < 3; i++) {
        uint64_t delta = (res.v[i].val >= session->last_counts[i]) ? (res.v[i].val - session->last_counts[i]) : 0;
        utils[i] = (uint32_t)((delta * 100) / (uint64_t)dt_ns);
        if (utils[i] > 100) utils[i] = 100;
        session->last_counts[i] = res.v[i].val;
    }

    session->last_time = now;
    return 0;
}