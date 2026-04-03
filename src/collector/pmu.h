#ifndef PMU_H
#define PMU_H

#include <stdint.h>
#include <time.h>

typedef struct {
    int group_fd;
    int fds[4];             // Increased to 4
    uint64_t last_counts[4]; // Increased to 4
    struct timespec last_time;
} pmu_session_t;

int pmu_init(pmu_session_t *session);
// Updated signature with uint32_t *mhz
int pmu_read(pmu_session_t *session, uint32_t utils[3], uint32_t *mhz, double *dt_sec);
uint32_t pmu_get_cpu_mhz(void);
void pmu_cleanup(pmu_session_t *session);

#endif