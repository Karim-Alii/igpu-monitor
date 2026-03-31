#define _GNU_SOURCE
#include "power.h"
#include <stdio.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>

static const unsigned long long configs[] = { 0x04, 0x02 }; // GPU, PKG
static const double scale = 2.3283064365386962890625e-10;

int power_init(power_session_t *session) {
    FILE *f = fopen("/sys/bus/event_source/devices/power/type", "r");
    if (!f) return -1;
    int type;
    fscanf(f, "%d", &type);
    fclose(f);

    struct perf_event_attr attr = { .type = (uint32_t)type, .size = sizeof(attr) };
    for (int i = 0; i < 2; i++) {
        attr.config = configs[i];
        session->fds[i] = (int)syscall(SYS_perf_event_open, &attr, -1, 0, -1, 0);
        if (session->fds[i] >= 0) read(session->fds[i], &session->last_energy[i], 8);
    }
    return 0;
}

int power_read(power_session_t *session, double dt_sec, uint32_t mw[2]) {
    for (int i = 0; i < 2; i++) {
        uint64_t current;
        if (session->fds[i] < 0 || read(session->fds[i], &current, 8) != 8) {
            mw[i] = 0;
            continue;
        }
        uint64_t delta = (current >= session->last_energy[i]) ? (current - session->last_energy[i]) : 0;

        // Systems Engineering: Scale Joules to Milliwatts
        double watts = (delta * scale) / dt_sec;
        mw[i] = (uint32_t)(watts * 1000.0);

        // Safety: Prevent impossible spikes during sleep/wake
        if (mw[i] > 100000) mw[i] = 0;

        session->last_energy[i] = current;
    }
    return 0;
}