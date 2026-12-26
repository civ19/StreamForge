#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "app_types.h"
#include <stdint.h>

extern QueueHandle_t empty_queue;
extern QueueHandle_t full_queue;

#define PKT_SIZE 16 //16 bytes
#define t_n 2

typedef struct {
    uint64_t rec, valid, seq_err, pkt_timeout, crc_malf, magic_malf;
} pipeline_stats_t;

typedef enum {
    PKT_OK = 0,
    PKT_MALF_MAGIC,
    PKT_MALF_CRC,
    PKT_SEQ_BREAK,
    PKT_NULL,
    PKT_TIMEOUT,
} pkt_result_t;

void buf_setup(void);
pkt_result_t process_received_packet(AppBuffer *finished_buf, bool *synced);
void consumer_task(void* pv);

void get_pipeline_stats(pipeline_stats_t *out);
void reset_pipeline_stats(void);
void print_stress_results(void);