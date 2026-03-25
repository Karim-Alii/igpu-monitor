#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 199309L
#endif
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <linux/perf_event.h>

#define SHM_NAME "/igpu_telemetry"

// Struct for Perf Read Format (matches PERF_FORMAT_GROUP | PERF_FORMAT_ID)
struct read_format {
    uint64_t nr;            /* Number of events */
    struct {
        uint64_t value;     /* The value of the event */
        uint64_t id;        /* PERF_FORMAT_ID */
    } values[3];
};

// Target 4: Sequence Counter for Atomicity
typedef struct {
    uint32_t sequence;     // Odd = Writing, Even = Stable
    uint32_t render_util;
    uint32_t blitter_util;
    uint32_t video_util;
    uint32_t gpu_mw;
    uint32_t pkg_mw;
    uint64_t timestamp;
    uint8_t  padding[24];  // Still hits 64 bytes total
} igpu_telemetry_t;

// Global constants
static const unsigned long i915_configs[] = { 0x0, 0x1000, 0x2000 };
static const unsigned long long power_configs[] = { 0x04, 0x02 };
static const double power_scale = 2.3283064365386962890625e-10;

// Global state
static volatile sig_atomic_t keep_running = 1;
static int group_fd = -1;
static int perf_fds[3] = {-1, -1, -1};
static int power_fds[2] = {-1, -1};
static uint64_t last_counts[3] = {0};
static uint64_t last_energy[2] = {0};
static double power_watts[2] = {0.0};
static struct timespec last_time;

// Syscall wrapper
static inline int perf_event_open(struct perf_event_attr *attr, pid_t pid,
                                  int cpu, int group_fd_p, unsigned long flags) {
    return (int)syscall(__NR_perf_event_open, attr, pid, cpu, group_fd_p, flags);
}

static void signal_handler(int sig) { (void)sig; keep_running = 0; }

static int get_pmu_type(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    int type;
    if (fscanf(f, "%d", &type) != 1) type = -1;
    fclose(f);
    return type;
}

static int init_perf_events(void) {
    int pmu_type = get_pmu_type("/sys/bus/event_source/devices/i915/type");
    if (pmu_type < 0) {
        fprintf(stderr, "Error: i915 PMU not found. Are you on an Intel system?\n");
        return -1;
    }

    struct perf_event_attr attr = {
        .type = (uint32_t)pmu_type,
        .size = sizeof(struct perf_event_attr),
        .read_format = PERF_FORMAT_GROUP | PERF_FORMAT_ID,
        .disabled = 1,
        .exclude_idle = 1
    };

    for (int i = 0; i < 3; i++) {
        attr.config = i915_configs[i];
        int fd = perf_event_open(&attr, -1, 0, group_fd, 0);
        if (fd < 0) {
            perror("perf_event_open failed for i915");
            return -1;
        }
        if (i == 0) group_fd = fd;
        perf_fds[i] = fd;
    }
    ioctl(group_fd, PERF_EVENT_IOC_ENABLE, PERF_IOC_FLAG_GROUP);
    clock_gettime(CLOCK_MONOTONIC, &last_time);
    return 0;
}

static int init_power_monitoring(void) {
    int pmu_type = get_pmu_type("/sys/bus/event_source/devices/power/type");
    if (pmu_type < 0) return -1;

    struct perf_event_attr attr = {
        .type = (uint32_t)pmu_type,
        .size = sizeof(struct perf_event_attr)
    };

    for (int i = 0; i < 2; i++) {
        attr.config = power_configs[i];
        power_fds[i] = perf_event_open(&attr, -1, 0, -1, 0);
        if (power_fds[i] >= 0) {
            if (read(power_fds[i], &last_energy[i], sizeof(uint64_t)) != sizeof(uint64_t)) {
                last_energy[i] = 0; // Handle incomplete read safely
            }
        }
    }
    return 0;
}

static void update_power_readings(double dt) {
    if (dt <= 0.0) return; // Prevent division by zero
    for (int i = 0; i < 2; i++) {
        uint64_t current;
        if (power_fds[i] >= 0 && read(power_fds[i], &current, sizeof(uint64_t)) == sizeof(uint64_t)) {
            uint64_t delta = (current >= last_energy[i]) ? (current - last_energy[i]) : 0;
            power_watts[i] = (delta * power_scale) / dt;
            last_energy[i] = current;
        }
    }
}

static void calculate_utilization_from_group(const struct read_format *results,
                                            int utilizations[3],
                                            double *time_delta_sec) {
    struct timespec current_time;
    clock_gettime(CLOCK_MONOTONIC, &current_time);

    long time_delta_ns = (current_time.tv_sec - last_time.tv_sec) * 1000000000L +
                         (current_time.tv_nsec - last_time.tv_nsec);

    if (time_delta_ns <= 0) {
        *time_delta_sec = 0.0;
        return;
    }

    *time_delta_sec = (double)time_delta_ns / 1e9;

    for (int i = 0; i < 3; i++) {
        uint64_t current_count = results->values[i].value;
        uint64_t count_delta = (current_count >= last_counts[i]) ?
                               (current_count - last_counts[i]) : 0;

        utilizations[i] = (int)((count_delta * 100) / (uint64_t)time_delta_ns);
        if (utilizations[i] > 100) utilizations[i] = 100;

        last_counts[i] = current_count;
    }
    last_time = current_time;
}

int main(void) {
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    if (init_perf_events() < 0 || init_power_monitoring() < 0) {
        fprintf(stderr, "Initialization failed. Do you have root/sudo privileges?\n");
        return 1;
    }

    int shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (shm_fd < 0) {
        perror("shm_open failed");
        return 1;
    }

    fchmod(shm_fd, 0666);

    if (ftruncate(shm_fd, sizeof(igpu_telemetry_t)) < 0) {
        perror("ftruncate failed");
        return 1;
    }

    igpu_telemetry_t *tele = mmap(NULL, sizeof(igpu_telemetry_t),
                                  PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (tele == MAP_FAILED) {
        perror("mmap failed");
        return 1;
    }

    struct read_format res;

    while (keep_running) {
        sleep(1);

        if (read(group_fd, &res, sizeof(res)) > 0) {
            int utils[3] = {0};
            double dt = 0.0;

            // Connect the calculation logic
            calculate_utilization_from_group(&res, utils, &dt);
            update_power_readings(dt);

            // Target 4: Atomic Write via Sequence Counter
            tele->sequence++;
            __sync_synchronize();

            tele->render_util  = (uint32_t)utils[0];
            tele->blitter_util = (uint32_t)utils[1]; // Restored blitter assignment
            tele->video_util   = (uint32_t)utils[2];
            tele->gpu_mw       = (uint32_t)(power_watts[0] * 1000);
            tele->pkg_mw       = (uint32_t)(power_watts[1] * 1000);
            tele->timestamp    = (uint64_t)time(NULL);

            __sync_synchronize();
            tele->sequence++;
        }
    }

    // Cleanup resources
    for (int i = 0; i < 3; i++) if (perf_fds[i] >= 0) close(perf_fds[i]);
    for (int i = 0; i < 2; i++) if (power_fds[i] >= 0) close(power_fds[i]);
    munmap(tele, sizeof(igpu_telemetry_t));
    shm_unlink(SHM_NAME);

    return 0;
}