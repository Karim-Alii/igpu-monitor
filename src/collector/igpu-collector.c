//
// Created by karim-ali on 11/17/25.
//#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <time.h>
#include <signal.h>


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <time.h>
#include <signal.h>]

// Debug mode
#ifdef DEBUG
#define DBG_PRINT(fmt, ...) fprintf(stderr, "DEBUG: " fmt, ##__VA_ARGS__)
#else
#define DBG_PRINT(fmt, ...)
#endif

static volatile sig_atomic_t keep_running = 1;

void signal_handler(int sig) {
    keep_running = 0;
    printf("\nReceived signal %d, shutting down...\n", sig);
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

const char *engine_names[] = {
    "render",
    "blitter",
    "video"
};


// Use the actual config values from your system
static const unsigned long i915_configs[] = {
    0x0,     // Render engine - from rcs0-busy
    0x1000,  // Blitter engine - from bcs0-busy
    0x2000,  // Video engine - from vcs0-busy
};

// Global state
static int perf_fds[ENGINE_MAX] = {-1, -1, -1};
static unsigned long last_counts[ENGINE_MAX] = {0};
static struct timespec last_time;

// Discover available i915 events
static void discover_i915_events(void) {
    printf("=== i915 PMU Discovery ===\n");

    // Check if i915 device exists
    FILE *type_file = fopen("/sys/bus/event_source/devices/i915/type", "r");
    if (!type_file) {
        printf("i915 PMU not available at /sys/bus/event_source/devices/i915/\n");
        printf("This is normal if you don't have Intel GPU or i915 driver loaded\n");
        return;
    }

    int pmu_type;
    if (fscanf(type_file, "%d", &pmu_type) != 1) {
        fclose(type_file);
        printf("Failed to read i915 PMU type\n");
        return;
    }
    fclose(type_file);
    printf("i915 PMU type: %d\n", pmu_type);

    // List available events
    printf("Available i915 events:\n");
    int ret = system("ls /sys/bus/event_source/devices/i915/events/ 2>/dev/null || echo 'No events directory found'");
    (void)ret; // Suppress unused warning

    printf("=======================\n\n");
}

// Initialize perf events
static int init_perf_events(void) {
    struct perf_event_attr attr;
    int i;

    discover_i915_events();

    FILE *type_file = fopen("/sys/bus/event_source/devices/i915/type", "r");
    if (!type_file) {
        fprintf(stderr, "ERROR: i915 PMU not found\n");
        fprintf(stderr, "Make sure:\n");
        fprintf(stderr, "1. You have Intel GPU with i915 driver\n");
        fprintf(stderr, "2. Check: lsmod | grep i915\n");
        fprintf(stderr, "3. Check: dmesg | grep i915\n");
        return -1;
    }

    int pmu_type;
    if (fscanf(type_file, "%d", &pmu_type) != 1) {
        fclose(type_file);
        fprintf(stderr, "ERROR: Cannot read i915 PMU type\n");
        return -1;
    }
    fclose(type_file);

    printf("Initializing i915 PMU counters (type %d)...\n", pmu_type);

    memset(&attr, 0, sizeof(attr));
    attr.type = pmu_type;
    attr.size = sizeof(attr);
    attr.config = 0;
    attr.disabled = 1;
    attr.exclude_kernel = 0;
    attr.exclude_hv = 1;
    attr.exclude_idle = 1;

    for (i = 0; i < ENGINE_MAX; i++) {
        attr.config = i915_configs[i];

        int fd = perf_event_open(&attr, -1, 0, -1, 0);
        if (fd < 0) {
            fprintf(stderr, "ERROR: perf_event_open for %s failed: %s\n",
                    engine_names[i], strerror(errno));

            if (errno == EACCES) {
                fprintf(stderr, "\n=== PERMISSION SOLUTIONS ===\n");
                fprintf(stderr, "1. Temporary: sudo ./igpu-collector\n");
                fprintf(stderr, "2. Capabilities: sudo setcap cap_perfmon=ep ./igpu-collector\n");
                fprintf(stderr, "3. Sysctl: sudo sysctl kernel.perf_event_paranoid=0\n");
                fprintf(stderr, "============================\n");
            }

            // Cleanup any successful FDs
            for (int j = 0; j < i; j++) {
                if (perf_fds[j] >= 0) {
                    close(perf_fds[j]);
                    perf_fds[j] = -1;
                }
            }
            return -1;
        }

        perf_fds[i] = fd;
        printf("✓ %s engine counter: fd=%d\n", engine_names[i], fd);
    }

    // Enable all counters
    for (i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            ioctl(perf_fds[i], PERF_EVENT_IOC_ENABLE, 0);
        }
    }

    // Get initial timestamp and counts
    clock_gettime(CLOCK_MONOTONIC, &last_time);
    for (i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            read(perf_fds[i], &last_counts[i], sizeof(last_counts[i]));
        }
    }

    printf("All PMU counters initialized successfully\n");
    return 0;
}

// Read counters with error handling
static int read_counters(unsigned long counts[ENGINE_MAX]) {
    int i;
    for (i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            ssize_t ret = read(perf_fds[i], &counts[i], sizeof(counts[i]));
            if (ret != sizeof(counts[i])) {
                DBG_PRINT("Read failed for %s: ret=%zd, errno=%d\n",
                         engine_names[i], ret, errno);
                return -1;
            }
        }
    }
    return 0;
}

// Calculate utilization percentages
static void calculate_utilization(unsigned long current_counts[ENGINE_MAX],
                                  int utilizations[ENGINE_MAX]) {
    struct timespec current_time;
    int i;

    clock_gettime(CLOCK_MONOTONIC, &current_time);

    long time_delta_ns = (current_time.tv_sec - last_time.tv_sec) * 1000000000L +
                         (current_time.tv_nsec - last_time.tv_nsec);

    if (time_delta_ns <= 0) {
        return;
    }

    for (i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            unsigned long count_delta = current_counts[i] - last_counts[i];
            utilizations[i] = (int)((count_delta * 100) / time_delta_ns);

            // Clamp to 0-100%
            if (utilizations[i] < 0) utilizations[i] = 0;
            if (utilizations[i] > 100) utilizations[i] = 100;

            last_counts[i] = current_counts[i];

            DBG_PRINT("%s: count=%lu, delta=%lu, util=%d%%\n",
                     engine_names[i], current_counts[i], count_delta, utilizations[i]);
        }
    }

    last_time = current_time;
}

// Cleanup function
static void cleanup(void) {
    int i;
    printf("\nCleaning up PMU counters...\n");
    for (i = 0; i < ENGINE_MAX; i++) {
        if (perf_fds[i] >= 0) {
            close(perf_fds[i]);
            printf("Closed %s counter (fd=%d)\n", engine_names[i], perf_fds[i]);
            perf_fds[i] = -1;
        }
    }
}

int main(int argc, char *argv[]) {
    printf("=== Intel GPU PMU Collector (C99) ===\n");
    printf("Low-Level Linux System Programming Learning Project\n\n");

    // Register signal handlers for clean shutdown
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    atexit(cleanup);

    // Initialize PMU counters
    if (init_perf_events() < 0) {
        fprintf(stderr, "Failed to initialize PMU events\n");
        fprintf(stderr, "This is expected - the learning is in debugging this!\n");
        return 1;
    }

    printf("\nCollecting GPU utilization at 1Hz (Press Ctrl+C to stop)\n");
    printf("Render  | Blitter | Video\n");
    printf("--------|---------|------\n");

    // Main collection loop
    while (keep_running) {
        unsigned long current_counts[ENGINE_MAX];
        int utilizations[ENGINE_MAX] = {0};

        sleep(1);

        if (read_counters(current_counts) == 0) {
            calculate_utilization(current_counts, utilizations);

            printf("\r%3d%%    | %3d%%    | %3d%%  ",
                   utilizations[ENGINE_RENDER],
                   utilizations[ENGINE_BLITTER],
                   utilizations[ENGINE_VIDEO]);
            fflush(stdout);
        } else {
            printf("\rERROR   | ERROR   | ERROR  ");
        }
    }

    printf("\nCollection stopped\n");
    return 0;
}