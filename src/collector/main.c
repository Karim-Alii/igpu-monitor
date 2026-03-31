#include "../../include/telemetry.h"
#include "pmu.h"
#include "power.h"
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>

static volatile sig_atomic_t keep_running = 1;
static void signal_handler(int sig) { (void)sig; keep_running = 0; }

int main() {
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    // 1. Initialize Hardware Modules
    pmu_session_t gpu;
    power_session_t rapl;

    if (pmu_init(&gpu) < 0) {
        fprintf(stderr, "Error: Could not initialize Intel GPU PMU\n");
        return 1;
    }
    if (power_init(&rapl) < 0) {
        fprintf(stderr, "Error: Could not initialize RAPL power counters\n");
        return 1;
    }

    // 2. Setup Shared Memory Segment
    int shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (shm_fd < 0) return 1;

    fchmod(shm_fd, 0666); // Ensure extension can read it
    if (ftruncate(shm_fd, sizeof(igpu_telemetry_t)) < 0) return 1;

    igpu_telemetry_t *tele = mmap(NULL, sizeof(igpu_telemetry_t),
                                  PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (tele == MAP_FAILED) return 1;
    // TARGET: Initialize the 'Binary Contract' version
    tele->version = TELEMETRY_VERSION;
    // 3. Main Telemetry Loop
    while (keep_running) {
        uint32_t utils[3] = {0};
        uint32_t mw[2] = {0};
        double dt = 0.0;

        // Read hardware metrics
        if (pmu_read(&gpu, utils, &dt) == 0) {
            power_read(&rapl, dt, mw);

            // Target 4: Seqlock Atomic Update
            tele->sequence++; // Start write (becomes odd)
            __sync_synchronize(); // Memory Barrier

            tele->render_util  = utils[0];
            tele->blitter_util = utils[1];
            tele->video_util   = utils[2];
            tele->gpu_mw       = mw[0];
            tele->pkg_mw       = mw[1];
            tele->timestamp    = (uint64_t)time(NULL);

            __sync_synchronize(); // Memory Barrier
            tele->sequence++; // End write (becomes even)
        }

        sleep(1);
    }

    // Cleanup
    shm_unlink(SHM_NAME);
    return 0;
}