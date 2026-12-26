#pragma once

#include <stdbool.h>

typedef struct pid_ctrl_t {
    float K_p;
    float Ki_ts;
    float e_prev;
    float u_prev;
    float u_max;
    float r;

} pid_ctrl_t;


void pid_init(pid_ctrl_t *ctrl, float K_p, float Ki_ts, float e_prev, float u_prev, float u_max, float r);

/*call if seeded*/
void seed_pid(pid_ctrl_t *ctrl, float e_prev);

/*update u*/
float pid_update(pid_ctrl_t *ctrl, float N);