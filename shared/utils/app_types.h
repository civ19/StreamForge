#pragma once
#include <inttypes.h>


typedef struct {
    uint8_t id;
    uint8_t *tx_buf;
    uint8_t *rx_buf;
} AppBuffer;

typedef struct {
    volatile uint8_t pace_cmd; 
    volatile uint8_t pace_seen;
    volatile uint32_t pkts_total;
} pipeline_ctx_t;