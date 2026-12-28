#include "buf_mgr.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"

#include "dma_mgr.h"
#include "forge_err.h"
#include "forge_log.h"
#include <string.h>
#include <assert.h>
#include <inttypes.h>
#include "spi_slave.h"
#include <stddef.h>
#include "pid_defs.h"

#define STRESS_TEST_BOUNDED   0     /*1 => old 30s stress run */

static const char* TAG = "BUFFERING";

static pipeline_stats_t p_stats;
size_t start_heap = 0;
size_t runtime_baseline_heap = 0;

static uint8_t exp_seq = 1;

#if STRESS_TEST_BOUNDED
    static const int64_t test_dur = 30000000;
#endif

QueueHandle_t empty_queue = NULL;
QueueHandle_t full_queue = NULL;

void get_pipeline_stats(pipeline_stats_t *out) {
    assert(out != NULL);

    *out = p_stats; //snapshot, making the out point to p stats 
}

void reset_pipeline_stats(void) {
    memset(&p_stats, 0x00, sizeof(p_stats));
    exp_seq = 1;
}

uint32_t get_pipeline_occupancy(void) {
    uint32_t occ = (uint32_t)(POOL_SIZE - uxQueueMessagesWaiting(empty_queue));
    return occ;
}

pkt_result_t process_received_packet(AppBuffer *finished_buf, bool *synced) {
    if(!finished_buf || !finished_buf->rx_buf) return PKT_NULL;

    //magic check
    if(finished_buf->rx_buf[0] != MAGIC_BYTE) {
        mutex_log('W', TAG, "Malformed packet detected! Dropping frame.");
        memset(finished_buf->rx_buf, 0x00, PKT_SIZE);
        memset(finished_buf->tx_buf, 0x00, PKT_SIZE);
        p_stats.magic_malf++;
        return PKT_MALF_MAGIC; //dropped
    }

    //crc check

    uint16_t exp_crc = (finished_buf->rx_buf[PKT_SIZE - 1] << 8) | finished_buf->rx_buf[PKT_SIZE-2];
    uint16_t actual_crc = esp_rom_crc16_le(0, finished_buf->rx_buf, DATA_SIZE);

    if(exp_crc != actual_crc) {
       // mutex_log('W', TAG, "CRC - Malformed packet detected! Dropping frame.");
        memset(finished_buf->rx_buf, 0x00, PKT_SIZE);
        memset(finished_buf->tx_buf, 0x00, PKT_SIZE);
        p_stats.crc_malf++;

        return PKT_MALF_CRC;

    }

    //seq check
    bool valid = true;

    uint8_t received_seq = finished_buf->rx_buf[1];
    if((*synced) == false) {
        exp_seq = received_seq;
        *synced = true; 
      //  mutex_log('I', TAG, "First packet caught! Synced sequence marker.");
    }

    if(received_seq != exp_seq) {
        if(xSemaphoreTake(printMutex, portMAX_DELAY)) {
            ESP_LOGW(TAG, "Sequences Malform[DMA]! Expected Seq %d but got %d. Attempting resync...", exp_seq, received_seq);   
            xSemaphoreGive(printMutex);
        }
        
        exp_seq = received_seq;
        valid = false;
        p_stats.seq_err++;
    }

    exp_seq++;

    memset(finished_buf->rx_buf, 0x00, PKT_SIZE);
    memset(finished_buf->tx_buf, 0x00, PKT_SIZE);

    if(valid) {
        p_stats.valid++; 
        return PKT_OK;
    }

    return PKT_SEQ_BREAK;
}


void consumer_task(void *pv) {
    pipeline_ctx_t *ctx = (pipeline_ctx_t *)pv;
    AppBuffer *finished_buf = NULL;
    
    bool synced = false;

    mutex_log('I', TAG, "Flushing stale buffer tokens on boot...");
    mutex_log('I', TAG, "Pipeline flushed. Starting operational sync.");

#if STRESS_TEST_BOUNDED
    while(test_dur - esp_timer_get_time() > 0) {
#else
    for(;;) {
#endif
    // mutex_log('I', TAG, "Ownership to CPU. Clearing bufs.");
        if(xQueueReceive(full_queue, &finished_buf, pdMS_TO_TICKS(1000))) {
            p_stats.rec++;
            vTaskDelay(pdMS_TO_TICKS(CONSUMER_DELAY_MS));

            process_received_packet(finished_buf, &synced); //processing our packet then we send it over
            xQueueSend(empty_queue, &finished_buf, 0); //send it even if it fails so we can continue the pipeline
            ctx->s_pkts_done++;

        } else { 
        // mutex_log('E', TAG, "Timeout failed. No new buffer on time to CPU. Continuing pipeline...");
            p_stats.pkt_timeout++;
        }
    }
    

#if STRESS_TEST_BOUNDED
    print_stress_results();

    vTaskDelete(NULL);
#endif
    
}
    
void print_stress_results(void) {
    size_t end_heap = heap_caps_get_free_size(MALLOC_CAP_DMA); //size in kb


    printf("Recieved packets: %" PRId64 "\n", p_stats.rec);
    printf("Valid packets: %" PRId64 "\n", p_stats.valid);
    printf("Sequence break packets: %" PRId64 "\n", p_stats.seq_err);
    printf("Malformed packets: %" PRId64 "\n", (p_stats.crc_malf + p_stats.magic_malf));
    printf("Task timeouts: %" PRId64 "\n\n", p_stats.pkt_timeout);

    printf("--- StreamForge Memory Analytics ---\n");
    printf("Fixed Infrastructure Cost:  %zu bytes\n", (start_heap - runtime_baseline_heap));
    printf("Sustained Processing Leak:  %zd bytes\n", (ssize_t)(runtime_baseline_heap - end_heap));
    printf("------------------------------------\n");
}
    


void buf_setup(void) {
    start_heap = heap_caps_get_free_size(MALLOC_CAP_DMA);

    empty_queue = xQueueCreate(POOL_SIZE, sizeof(AppBuffer *)); //size of ptrs to bufs
    full_queue = xQueueCreate(POOL_SIZE, sizeof(AppBuffer *)); 
    
    init_slave_engine_bufs(empty_queue);




}
