#ifndef POWER_H
#define POWER_H

#include <stdint.h>

typedef struct {
    int fds[2];
    uint64_t last_energy[2];
} power_session_t;

int power_init(power_session_t *session);
int power_read(power_session_t *session, double dt_sec, uint32_t mw[2]);

#endif