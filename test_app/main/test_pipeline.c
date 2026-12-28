#include "unity.h"
#include "fff.h"
#include "spi_slave.h"
#include "buf_mgr.h"

#include "forge_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "app_types.h"
#include "pid_defs.h"


DECLARE_FAKE_VALUE_FUNC(void *, dma_alloc, size_t);

/* allocator based on dma_alloc to prevent the other fake's hijack */

static void *real_dma_alloc_forwarder(size_t size) {
    return heap_caps_malloc(size, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
} 
/* integration processing test */
void test_pipeline_MalformedPacket_ShouldBypassDownstreamAndSafelyRecycle(void) {
    //ARRANGE
    dma_alloc_fake.custom_fake = real_dma_alloc_forwarder;

    printMutex = xSemaphoreCreateMutex();

    //make bufs
    /* Starting pipeline and spinning up our first queue */
    //ACT
    buf_setup();


    AppBuffer *dma_intercept = NULL;
    BaseType_t ret;
    ret = xQueueReceive(empty_queue, &dma_intercept, portMAX_DELAY); /* When we spin up buf setup, we should use our dma intercept buf to  catch it*/
    /*But it *should* pass*/
    TEST_ASSERT_EQUAL_INT_MESSAGE(pdPASS, ret, "DMA Failed to intercept the buffer from CPU.");

    /* configuring the buffer for mock test*/
    dma_intercept->rx_buf[0] = 0x3C; /*Bad magic byte*/
    dma_intercept->rx_buf[1] = 0x22;


    /*Sending it to cpu, just like production*/
    ret = xQueueSend(full_queue, &dma_intercept, 0);
    TEST_ASSERT_EQUAL_INT_MESSAGE(pdPASS, ret, "DMA Failed to send the buffer to the CPU.");

    /* CPU side: giving the address of the dma buffer to cpu so it can point to it too*/
    AppBuffer *cpu_intercept = NULL;
    ret = xQueueReceive(full_queue, &cpu_intercept, portMAX_DELAY);
    TEST_ASSERT_EQUAL_INT(pdPASS, ret);
    
    bool mock_sync = false;

    /*processing the buffer */
    bool result = process_received_packet(cpu_intercept, &mock_sync);
    TEST_ASSERT_EQUAL_INT_MESSAGE(result, PKT_MALF_MAGIC, "bad magic should be PKT_MALF_MAGIC.");

    
    ret = xQueueSend(empty_queue, &cpu_intercept, 0); /*sending the queue and putting it on cpu buf*/
    TEST_ASSERT_EQUAL_INT_MESSAGE(pdPASS, ret, "CPU Failed to send the buffer to DMA.");

    /* making sure it recycled the buffer */
    AppBuffer *pool_filler_buf = NULL;
    AppBuffer *recycled_buf = NULL; 

    // Flushing the other pre-allocated buffers (bufs[1],...,bufs[C-1]) that was already waiting in the FIFO 
    for(int i=0; i<POOL_SIZE - 1; i++) {
        ret = xQueueReceive(empty_queue, &pool_filler_buf, portMAX_DELAY);
        TEST_ASSERT_EQUAL_INT(pdPASS, ret);
    }
    

    // Now, the next buffer in line is guaranteed to be te recycled dma_intercept block
    ret = xQueueReceive(empty_queue, &recycled_buf, portMAX_DELAY); 
    TEST_ASSERT_EQUAL_INT(pdPASS, ret);

    // This assertion will now PASS successfully!
    TEST_ASSERT_EQUAL_PTR(dma_intercept, recycled_buf); 

    // Verify whole-array sanitation on the recycled buffer block
    for(int i = 0; i < PKT_SIZE; i++) {
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0x00, recycled_buf->rx_buf[i], "CPU failed to clear RX buf.");
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0x00, recycled_buf->tx_buf[i], "CPU failed to clear TX buf.");
    }

}
