#include "spi_slave_pipeline/spi_slave.h"
#include "esp_err.h"
#include "buffering/buf_mgr.h"

#include "forge_err.h"
#include "forge_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "pid_task.h"
#include "app_types.h"
#include "pid.h"
#include "pid_task.h"

static const char* TAG = "MAIN_SLAVE";
extern size_t start_heap;
extern size_t runtime_baseline_heap;

static pipeline_ctx_t s_ctx = {0};
static pid_ctrl_t s_pid = {0};

void app_main(void) {

    printMutex = xSemaphoreCreateMutex();

    esp_err_t err;

    buf_setup();
    CHECK_ERR(err = init_slave_bus(), return);
    
    xTaskCreatePinnedToCore(slave_transmit_task, "SlaveTransmit", 8192, (void *)&s_ctx, 5, NULL, 1);
    
    xTaskCreatePinnedToCore(consumer_task, "ConsumerTask", 8192, (void*)&s_ctx, 5, NULL,  0);

    //xTaskCreatePinnedToCore(pid_recon_task, "PidRecon", 4096, (void *)&s_ctx, 4, NULL, 0);
    xTaskCreatePinnedToCore(pid_control_task, "PidControl", 4096, (void*)&s_pid, 4, NULL, 0);

    runtime_baseline_heap = heap_caps_get_free_size(MALLOC_CAP_DMA);
    


}