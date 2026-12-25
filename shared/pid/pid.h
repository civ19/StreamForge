#pragma once

#include <stdbool.h>

typedef struct pid_ctrl_t {
    float K_p;
    float Ki_ts;
    float T_s;
    float e_prev;
    float u_prev;
    float u_max;
    float r;
    bool seeded; //first tick, no derivative kick 

} pid_ctrl_t;


void pid_init(pid_ctrl_t *ctrl, float K_p, float Ki_ts, float e_prev, float u_max, float r);

/*update u*/
void pid_update(pid_ctrl_t *ctrl, float N);