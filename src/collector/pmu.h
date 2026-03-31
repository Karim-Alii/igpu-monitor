#ifndef PMU_H
#define PMU_H

#include <stdint.h>
#include <time.h>

typedef struct {
    int group_fd;
    int fds[3];
    uint64_t last_counts[3];
    struct timespec last_time;
} pmu_session_t;

int pmu_init(pmu_session_t *session);
int pmu_read(pmu_session_t *session, uint32_t utils[3], double *dt_sec);
void pmu_cleanup(pmu_session_t *session);

#endif