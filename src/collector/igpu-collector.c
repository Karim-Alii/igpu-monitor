// Created by karim-ali on 11/17/25.
// Enhanced with RAPL power monitoring and JSON output

#define _POSIX_C_SOURCE 199309L
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>

// Output file configuration
#define OUTPUT_FILE "/tmp/igpu_monitor.json"
#define OUTPUT_FILE_TMP "/tmp/igpu_monitor.json.tmp"

// Debug mode - remove for production
#ifdef DEBUG
#define DBG_PRINT(fmt, ...) fprintf(stderr, "DEBUG: " fmt, ##__VA_ARGS__)
#else
#define DBG_PRINT(fmt, ...)
#endif

static volatile sig_atomic_t keep_running = 1;

void signal_handler(int sig) {
    keep_running = 0;
}

// perf_event_open syscall wrapper
static int perf_event_open(struct perf_event_attr *attr, pid_t pid,
                           int cpu, int group_fd, unsigned long flags) {
    int fd = syscall(__NR_perf_event_open, attr, pid, cpu, group_fd, flags);
    DBG_PRINT("perf_event_open: fd=%d, errno=%d\n", fd, errno);
    return fd;
}

// Engine types
typedef enum {
    ENGINE_RENDER = 0,
    ENGINE_BLITTER,
    ENGINE_VIDEO,
    ENGINE_MAX
} engine_type_t;

// Power monitoring types
typedef enum {
    POWER_GPU = 0,
    POWER_PKG,
    POWER_MAX
} power_type_t;

const char *engine_names[] = {
    "render",
    "blitter",
    "video"
};

const char *power_names[] = {
    "GPU",
    "Package"
};

// i915 configs
static const unsigned long i915_configs[] = {
    0x0,      // Render
    0x1000,   // Blitter
    0x2000,   // Video
};

// Power event configs from your system
static const unsigned long long power_configs[] = {
    0x04,  // GPU energy
    0x02,  // Package energy
};

// Global state
static int perf_fds[ENGINE_MAX] = {-1, -1, -1};
static unsigned long last_counts[ENGINE_MAX] = {0};
static struct timespec last_time;

// Power monitoring state
static int power_fds[POWER_MAX] = {-1, -1};
static unsigned long long last_energy[POWER_MAX] = {0};
static double power_watts[POWER_MAX] = {0.0};
static const double power_scale = 2.3283064365386962890625e-10;

// Write metrics to JSON file
static void write_json_output(int utilizations[ENGINE_MAX], double power[POWER_MAX]) {
    FILE *fp = fopen(OUTPUT_FILE_TMP, "w");
    if (!fp) {
        return;
    }

    time_t now = time(NULL);

    fprintf(fp, "{\n");
    fprintf(fp, "  \"timestamp\": %ld,\n", now);
    fprintf(fp, "  \"engines\": {\n");
    fprintf(fp, "    \"Render\": %d,\n", utilizations[ENGINE_RENDER]);
    fprintf(fp, "    \"Blitter\": %d,\n", utilizations[ENGINE_BLITTER]);
    fprintf(fp, "    \"Video\": %d\n", utilizations[ENGINE_VIDEO]);
    fprintf(fp, "  },\n");
    fprintf(fp, "  \"power\": {\n");
    fprintf(fp, "    \"GPU\": %.2f,\n", power[POWER_GPU]);
    fprintf(fp, "    \"Package\": %.2f\n", power[POWER_PKG]);
    fprintf(fp, "  }\n");
    fprintf(fp, "}\n");

    fclose(fp);

    // Atomic rename to prevent partial reads
    rename(OUTPUT_FILE_TMP, OUTPUT_FILE);
}

static int get_power_pmu_type(void) {
    FILE *fp = fopen("/sys/bus/event_source/devices/power/type", "r");
    if (!fp) return -1;

    int pmu_type;
    if (fscanf(fp, "%d", &pmu_type) != 1) {
        fclose(fp);
        return -1;
    }

    fclose(fp);
    return pmu_type;
}

static int init_power_monitoring(void) {
    struct perf_event_attr attr;
    int i;

    int pmu_type = get_power_pmu_type();
    if (pmu_type < 0) {
        return -1;
    }

    for (i = 0; i < POWER_MAX; i++) {
        memset(&attr, 0, sizeof(attr));
        attr.type = pmu_type;
        attr.size = sizeof(attr);
        attr.config = power_configs[i];
        attr.disabled = 0;
        attr.inherit = 0;
        attr.exclude_kernel = 0;
        attr.exclude_hv = 0;
        attr.exclude_idle = 0;

        int fd = perf_event_open(&attr, -1, 0, -1, 0);
        if (fd >= 0) {
            power_fds[i] = fd;
            read(fd, &last_energy[i], sizeof(last_energy[i]));
        }
    }

    return (power_fds[POWER_GPU] >= 0 || power_fds[POWER_PKG] >= 0) ? 0 : -1;
}

static void update_power_readings(double time_delta_sec) {
    for (int i = 0; i < POWER_MAX; i++) {
        if (power_fds[i] < 0) {
            power_watts[i] = 0.0;
            continue;
        }

        unsigned long long current_energy;
        if (read(power_fds[i], &current_energy, sizeof(current_energy)) != sizeof(current_energy)) {
            power_watts[i] = 0.0;
            continue;
        }

        if (current_energy < last_energy[i]) {
            last_energy[i] = current_energy;
            continue;
        }

        unsigned long long energy_delta = current_energy - last_energy[i];
        double energy_joules = energy_delta * power_scale;
        power_watts[i] = energy_joules / time_delta_sec;
        last_energy[i] = current_energy;

        DBG_PRINT("%s: delta=%llu, energy=%.6fJ, time=%.3fs, power=%.2fW\n",
                 power_names[i], energy_delta, energy_joules, time_delta_sec, power_watts[i]);
    }
}

static int init_perf_events(void) {
    struct perf_event_attr attr;

    FILE *type_file = fopen("/sys/bus/event_source/devices/i915/type", "r");
    if (!type_file) {
        return -1;
    }

    int pmu_type;
    if (fscanf(type_file, "%d", &pmu_type) != 1) {
        fclose(type_file);
        return -1;
    }
    fclose(type_file);

    memset(&attr, 0, sizeof(attr));
    attr.type = pmu_type;
    attr.size = sizeof(attr);
    attr.disabled = 1;
    attr.exclude_kernel = 0;
    attr.exclude_hv = 1;
    attr.exclude_idle = 1;

    for (int i = 0; i < ENGINE_MAX; i++) {
        attr.config = i915_configs[i];
        int fd = perf_event_open(&attr, -1, 0, -1, 0);

        if (fd < 0) {
            for (int j = 0; j < i; j++) {
                if (perf_fds[j] >= 0) close(perf_fds[j]);
            }
            return -1;
        }

        perf_fds[i] = fd;
    }

    for (int i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            ioctl(perf_fds[i], PERF_EVENT_IOC_ENABLE, 0);
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &last_time);
    for (int i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            read(perf_fds[i], &last_counts[i], sizeof(last_counts[i]));
        }
    }

    return 0;
}

static int read_counters(unsigned long counts[ENGINE_MAX]) {
    for (int i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            if (read(perf_fds[i], &counts[i], sizeof(counts[i])) != sizeof(counts[i])) {
                return -1;
            }
        }
    }
    return 0;
}

static void calculate_utilization(unsigned long current_counts[ENGINE_MAX],
                                  int utilizations[ENGINE_MAX],
                                  double *time_delta_sec) {
    struct timespec current_time;
    clock_gettime(CLOCK_MONOTONIC, &current_time);

    long time_delta_ns = (current_time.tv_sec - last_time.tv_sec) * 1000000000L +
                        (current_time.tv_nsec - last_time.tv_nsec);

    if (time_delta_ns <= 0) return;

    *time_delta_sec = time_delta_ns / 1e9;

    for (int i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            unsigned long count_delta = current_counts[i] - last_counts[i];
            utilizations[i] = (int)((count_delta * 100) / time_delta_ns);
            if (utilizations[i] < 0) utilizations[i] = 0;
            if (utilizations[i] > 100) utilizations[i] = 100;
            last_counts[i] = current_counts[i];
            DBG_PRINT("%s: count=%lu, delta=%lu, util=%d%%\n",
                     engine_names[i], current_counts[i], count_delta, utilizations[i]);
        }
    }

    last_time = current_time;
}

static void cleanup(void) {
    for (int i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            close(perf_fds[i]);
            perf_fds[i] = -1;
        }
    }
    for (int i = 0; i < POWER_MAX; i++) {
        if (power_fds[i] >= 0) {
            close(power_fds[i]);
            power_fds[i] = -1;
        }
    }
    unlink(OUTPUT_FILE);
}

int main(void) {
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    atexit(cleanup);

    if (init_perf_events() < 0) {
        return 1;
    }

    init_power_monitoring();

    // Daemon mode - no console output
    while (keep_running) {
        unsigned long current_counts[ENGINE_MAX];
        int utilizations[ENGINE_MAX] = {0};
        double time_delta_sec = 0.0;

        sleep(1);

        if (read_counters(current_counts) == 0) {
            calculate_utilization(current_counts, utilizations, &time_delta_sec);
            update_power_readings(time_delta_sec);
            write_json_output(utilizations, power_watts);
        }
    }

    return 0;
}
