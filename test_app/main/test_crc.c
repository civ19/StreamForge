#include "unity.h"
#include "fff.h"
#include "app_types.h"
#include "forge_log.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_rom_crc.h"

#include "spi_slave.h"
#include "buf_mgr.h"
#include "pid_defs.h"
#include "dma_mgr.h"

FAKE_VALUE_FUNC(void *, dma_alloc, size_t);

//static uint8_t fake_dma_mempool[256]; //fake memory pool so we dont work with null pointers
void setUp(void) {
    RESET_FAKE(dma_alloc);

   // dma_alloc_fake.return_val = fake_dma_mempool;
}

void tearDown(void) {
    
}

void test_dma_alloc_returns_null_cleanly(void) {
    //ARRANGE
    dma_alloc_fake.return_val = NULL; //should return null
    
    
    uint8_t *tx[1] = {0};
    uint8_t *rx[1] = {0};

    esp_err_t ret = scale_buf_alloc(tx, rx, 1, 16);
    TEST_ASSERT_EQUAL_HEX32(ESP_ERR_NO_MEM, ret);

}

void test_wrong_magic_byte_gets_dropped(void) {
    //ARRANGE
    
    uint8_t mock_rx_data[PKT_SIZE] = {0};
    uint8_t mock_tx_data[PKT_SIZE] = {0};

    mock_rx_data[0] = 0x3A;
    mock_rx_data[1] = 0x05;

    AppBuffer mock_buf = {
        .id = 1,
        .rx_buf = mock_rx_data,
        .tx_buf = mock_tx_data
    };

    bool mock_sync_state = false;

    //ACT
    bool result = process_received_packet(&mock_buf, &mock_sync_state);
    
    //ASSERT
    TEST_ASSERT_EQUAL_INT_MESSAGE(result, PKT_MALF_MAGIC, "Streamforge failed to drop a packet with a bad magic byte!");

    for(int i = 0; i<PKT_SIZE; i++) {
        TEST_ASSERT_EQUAL(0x00,mock_rx_data[i]);
        TEST_ASSERT_EQUAL(0x00, mock_tx_data[i]);
    }
    
}

void test_wrong_seq_gets_dropped(void)
{
    printMutex = xSemaphoreCreateMutex();
    //test config 
    uint8_t rx[PKT_SIZE];
    uint8_t tx[PKT_SIZE];
    AppBuffer buf = { 
        .id = 1, 
        .rx_buf = rx, 
        .tx_buf = tx 
    };
    bool synced = false;

    /* packet 1: syncs, seq 5 */
    memset(rx, 0, PKT_SIZE); 
    memset(tx, 0, PKT_SIZE);
    rx[0] = MAGIC_BYTE; 
    rx[1] = 5;

    uint16_t crc_val = esp_rom_crc16_le(0, rx, DATA_SIZE);
    rx[PKT_SIZE-2] = (uint8_t)(crc_val & 0xFF); rx[PKT_SIZE-1] = (uint8_t)(crc_val >> 8);
    TEST_ASSERT_EQUAL(PKT_OK, process_received_packet(&buf, &synced));

    /* packet 2: seq jumps to 9 -> break */
    memset(rx, 0, PKT_SIZE);
    rx[0] = MAGIC_BYTE; rx[1] = 9;
    crc_val = esp_rom_crc16_le(0, rx, DATA_SIZE);
    rx[PKT_SIZE-2] = (uint8_t)(crc_val & 0xFF); rx[PKT_SIZE-1] = (uint8_t)(crc_val >> 8);
    TEST_ASSERT_EQUAL(PKT_SEQ_BREAK, process_received_packet(&buf, &synced));

    /* both paths must have cleared the buffer */
    for (int i = 0; i < PKT_SIZE; i++) TEST_ASSERT_EQUAL(0x00, rx[i]);
}

