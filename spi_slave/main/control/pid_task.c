#include "pid_task.h"
#include "buf_mgr.h"
#include "app_types.h"
#include "pid.h"
#include "pid_defs.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include <stdio.h>



static uint8_t u_to_pace_ms(float u) {
    //turn u to pace ms. and clampiung u
    if(u <= 0.0f) return (uint8_t)PACE_SLOWEST_MS;  //return slowest rate we can do if u is at an impossible value 
    if(u>= U_MAX) return (uint8_t)PACE_FASTEST_MS; 

    float ms = (float)TS_MS/u;
    //clamping ms
    if(ms < PACE_FASTEST_MS) ms = PACE_FASTEST_MS; //if too fast
    if(ms > PACE_SLOWEST_MS) ms = PACE_SLOWEST_MS; //if too slow
    

    return (uint8_t)(ms + 0.5f); //rounding otherwise itll truncate
}

void pid_control_task(void *pv) {
    pipeline_ctx_t *ctx = (pipeline_ctx_t *)pv;
    assert(ctx != NULL);
    static pid_ctrl_t s_pid;

    //pid ctrl config
    pid_init(&s_pid, K_P, KI_TS, 0.0f, /*u_prev: 35 is the delay d*/(float)TS_MS/CONSUMER_DELAY_MS, U_MAX, R);

    TickType_t t_prev = xTaskGetTickCount(); //timestamp for T_s delay
    uint32_t d_prev = ctx->s_pkts_done;

    bool link_active = false;

    printf("t_n,N_k,u_k,pace_cmd,pace_seen,delta_d\n");

    for(;;) {        
        uint32_t N_k = get_pipeline_occupancy();
        static uint32_t hwm_n = 0;
        if (++hwm_n >= 100) {
            hwm_n = 0;
            printf("#hwm pid=%u\n", (unsigned)uxTaskGetStackHighWaterMark(NULL));
        }

        //heap every 10s
        static uint32_t heap = 0;
        if(++heap >= 1000) {
            heap = 0;
            printf("#heap,%u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA));
        }

        //pipeline stats every 10s
        static uint32_t stat_n = 0;
        if(++stat_n >= 1000) {
            stat_n=0;
            pipeline_stats_t st;
            get_pipeline_stats(&st);
            printf("#stats,%" PRId64 ",%" PRId64 ",%" PRId64 ",%" PRId64 ",%" PRId64 ",%" PRId64 "\n",
           st.rec, st.valid, st.seq_err, st.magic_malf, st.crc_malf, st.pkt_timeout);
        }
        
        //if the link isnt actually active, dont integrate. keep at eq until we link
        if(ctx->pace_seen == 0) {
            ctx->pace_cmd = 35;
            d_prev = ctx->s_pkts_done;
            vTaskDelayUntil(&t_prev, pdMS_TO_TICKS(TS_MS));

            continue; //ch4ecking again next sample
        }

        //ONLY integrating when active
        if(!link_active) {
            seed_pid(&s_pid, R - (float)N_k); //e_prev should be 0 
            //finding u0
            float u0 = (float)TS_MS/(float)ctx->pace_seen;
            s_pid.u_prev = u0;

            link_active = true;
        }

        //set pace cmd by finding u
        float u_k = pid_update(&s_pid, (float)N_k);
        ctx->pace_cmd = u_to_pace_ms(u_k);

        //find d_k
        uint32_t d_k = ctx->s_pkts_done;
        uint32_t delta_d = d_k - d_prev;
        d_prev = d_k;


        printf("%lld,%lu,%.3f,%u,%u,%lu\n",
            (long long)(esp_timer_get_time() / 1000),
            (unsigned long)N_k,
            (double)u_k,
            (unsigned)ctx->pace_cmd,
            (unsigned)ctx->pace_seen,
            (unsigned long)delta_d);
        vTaskDelayUntil(&t_prev, pdMS_TO_TICKS(TS_MS));
    }

    

}

void pid_recon_task(void *pv) {
    pipeline_ctx_t *ctx = (pipeline_ctx_t *)pv;

    pid_ctrl_t s_pid;
    pid_init(&s_pid, K_P, KI_TS, 0.0f, (float)TS_MS/CONSUMER_DELAY_MS, U_MAX, R);

    uint64_t t_resp_ms = 0; //response time to cmd
    uint64_t t_cmd_switch_ms = 0;

    uint32_t N_prev = 2; //primed floor
    TickType_t last = xTaskGetTickCount();
    uint32_t pkts_prev = 0;

    uint32_t done_prev = 0;
    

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
          //  printf("# T_d = %" PRIu64 " ms (t_cmd=%" PRIu64 ", t_resp=%" PRIu64 ")\n",
           //     (t_resp_ms - t_cmd_switch_ms), t_cmd_switch_ms, t_resp_ms);
        }

        //finding d
        uint32_t done_total = ctx->s_pkts_done;
        uint32_t delta_d = done_total - done_prev;
        done_prev = done_total;

        int64_t snapshot_ms =  esp_timer_get_time()/1000;
       // printf("%" PRId64 ", N_k: %" PRIu32 ", pace: %" PRIu8 ", pkts/sec: %" PRIu32 ", delta_d: %" PRIu32 "\n",
       //snapshot_ms, N_k, curr_pace, delta_pkts, delta_d);

        static uint32_t win_ticks = 0;
        static uint32_t win_done_start = 0;

        if (win_ticks == 0) {
            win_done_start = ctx->s_pkts_done;
        }
        win_ticks++;

        if (win_ticks >= 100) { // every 100 ticks (1.0 s)
            uint32_t completed = ctx->s_pkts_done - win_done_start;
            float d_est = (float)completed / (float)win_ticks;
            printf("# window=%lu ticks, completed=%lu -> d = %.4f pkts/tick\n",
                (unsigned long)win_ticks, (unsigned long)completed, d_est);
            win_ticks = 0;
        }

        //making sure it doesnt poll the cpu every picosecond
        N_prev = N_k;
        vTaskDelayUntil(&last, pdMS_TO_TICKS(TS_MS));

    }

}