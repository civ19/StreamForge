#include "pid.h"
#include <assert.h>
#include <stddef.h>

void pid_init(pid_ctrl_t *ctrl, float K_p, float Ki_ts, float e_prev, float u_prev, float u_max, float r) {

    assert(ctrl != NULL);
    //controller config
    ctrl->K_p = K_p;
    ctrl->Ki_ts = Ki_ts;
    ctrl->e_prev = e_prev;
    ctrl->u_prev = u_prev;
    ctrl->u_max = u_max;
    ctrl->r = r;
    
}

void seed_pid(pid_ctrl_t *ctrl, float e_prev) {
    assert(ctrl != NULL);

    ctrl->e_prev = e_prev;
}


float pid_update(pid_ctrl_t *ctrl, float N) {
    //update u
    //find e
    assert(ctrl != NULL);
    
    float k_p = ctrl->K_p;
    float ki_ts = ctrl->Ki_ts;

    float e_k = ctrl->r - N;
    float delta_u = k_p*(e_k- ctrl->e_prev) + ki_ts*e_k;
    float u_k = ctrl->u_prev + delta_u;

    //clamp u_k
    if(u_k > ctrl->u_max) u_k = ctrl->u_max;
    if(u_k < 0.0f) u_k = 0.0f;

    ctrl->e_prev = e_k;
    ctrl->u_prev = u_k;

    return u_k;
}
