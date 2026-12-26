#include "pid_task.h"
#include "buf_mgr.h"
#include "app_types.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include <stdio.h>
#include <inttypes.h>

#define TS_MS 10

void pid_task(void *pv) {
    
}

void pid_recon_task(void *pv) {
    pipeline_ctx_t *ctx = (pipeline_ctx_t *)pv;

    uint64_t t_resp_ms = 0; //response time to cmd
    uint64_t t_cmd_switch_ms = 0;

    uint32_t N_prev = 2; //primed floor
    TickType_t last = xTaskGetTickCount();
    uint32_t pkts_prev = 0;

    printf("t_ms,N,pace_seen,pkts\n"); //csv header

    for(;;) {
        uint64_t now_ms = esp_timer_get_time()/1000;

        //find last packets
        uint32_t N_k = get_pipeline_occupancy(); 
        uint32_t pkts_total = ctx->pkts_total;
        uint8_t curr_pace = ctx->pace_seen; //current pace
        //as soon as t_pace switches to 20 we log the timestamp
        if(t_cmd_switch_ms == 0 && curr_pace == 20) t_cmd_switch_ms = now_ms;

        uint32_t delta_pkts = pkts_total - pkts_prev;
        pkts_prev = pkts_total; //updating last

        //first time n goes above baseline but saturating
        if(t_cmd_switch_ms != 0 && t_resp_ms == 0 && N_k > N_prev && N_k > 3) {
            t_resp_ms = now_ms;
            printf("# T_d = %" PRId64 " ms (t_cmd=%" PRId64 ", t_resp=%" PRId64 ")\n",
               (t_resp_ms - t_cmd_switch_ms), t_cmd_switch_ms, t_resp_ms);
        }
/*
        printf("%" PRId64 ",%lu,%u,%lu\n",
               esp_timer_get_time() / 1000, //time elapsed in ms
               (unsigned long)N_k,
               (unsigned)curr_pace,
               (unsigned long)delta_pkts);*/

        //making sure it doesnt poll the cpu every picosecond
        N_prev = N_k;
        vTaskDelayUntil(&last, pdMS_TO_TICKS(TS_MS));

    }

}