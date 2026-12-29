#include "spi_master.h"

#include "driver/spi_master.h"
#include "driver/gpio.h"
#include <string.h>
#include "esp_log.h"
#include <assert.h>
#include "esp_rom_crc.h"
#include "esp_timer.h"

#include "forge_err.h"
#include "forge_log.h"
#include "dma_mgr.h"
#include "pid_defs.h"

//esp32 base
#define MOSI GPIO_NUM_23
#define MISO GPIO_NUM_19
#define SCLK GPIO_NUM_18
#define CS   GPIO_NUM_5



static const char *TAG = "SPI_MASTER";

spi_device_handle_t master_handle; 

esp_err_t init_spi_bus(void) {
    spi_bus_config_t bus_conf = {};
    bus_conf.mosi_io_num = MOSI;
    bus_conf.miso_io_num = MISO;
    bus_conf.sclk_io_num = SCLK;
    bus_conf.quadhd_io_num = -1;
    bus_conf.quadwp_io_num = -1;
    bus_conf.max_transfer_sz = 1024;
    

    esp_err_t ret;

    
    CHECK_ERR(ret = spi_bus_initialize(SPI2_HOST, &bus_conf, SPI_DMA_CH_AUTO), return ret); //error checking

    #if VERBOSE_MASTER
    mutex_log('E', TAG, "SPI Physical Bus Initialized Successfully.");
    #endif
    return ESP_OK;
}

esp_err_t init_spi_devs(void) {
    spi_device_interface_config_t dev_conf = {
        .clock_speed_hz = 8 * 1000 * 1000, //8mhz
        .mode = 0,
        .spics_io_num = CS, //cs gpio
        .queue_size = 1, 
    };

    esp_err_t ret;

    CHECK_ERR(ret = spi_bus_add_device(SPI2_HOST, &dev_conf, &master_handle), return ret);
    #if VERBOSE_MASTER
    mutex_log('I', TAG, "SPI Dev Interface Initialized Successfully.");
    #endif
    return ESP_OK;

}

spi_transaction_t init_trans(uint8_t *tx_buf, uint8_t *rx_buf, size_t p_size) { //since i want the ptr to the buffers not the values in it

    spi_transaction_t _trans = {};
    _trans.tx_buffer = tx_buf;
    _trans.rx_buffer = rx_buf;
    _trans.length = p_size * 8; //16 bytes, 8 bits per byte

    return _trans; //also this is just a helper function to generate transactions. will be good for scale/when you want alot of transactions asyncrhonously

}

esp_err_t check_bufs(uint8_t* tx_buf, uint8_t* rx_buf, const char* msg) {

    if (tx_buf == NULL || rx_buf == NULL) { //validation check 
        mutex_log('E', TAG, msg);
        free(tx_buf);
        free(rx_buf);
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

esp_err_t scale_buf_alloc(uint8_t** tx_buf, uint8_t** rx_buf, size_t n_bufs, size_t bytes) {
    
    esp_err_t ret;

    for(int i = 0; i<n_bufs; i++) { //allocating the bytes. n_bufs ius number of buffers were doing, which is equal to the trasnactions numnber
        tx_buf[i] = dma_alloc(bytes);
        rx_buf[i] = dma_alloc(bytes);

        ret = check_bufs(tx_buf[i], rx_buf[i], "dma_alloc Pre loop failed. No Memory.");
        if (ret != ESP_OK) return ret;
    }

    return ESP_OK;
}



void master_transmit_task(void *pv) { 

    
    uint32_t pace_ms = PACE_BOOT_MS; //current T_s

    size_t packet_size = 16; //16 for 16 bytes
    esp_err_t ret;

    spi_transaction_t _trans[t_n]; //arr of transactions
    spi_transaction_t *trans_addr[t_n];

    uint8_t tx_data[packet_size];

    uint8_t *tx_buf[t_n]; //ptrs to the buffers were gonna allocate later
    uint8_t *rx_buf[t_n];
    static uint8_t val = 0;

    tx_data[0] = MAGIC_BYTE;


    //allocating bufs then checking if any of the buf allocs failed
    ret = scale_buf_alloc(tx_buf, rx_buf, t_n, packet_size);
    if (ret != ESP_OK) vTaskDelete(NULL);


    //initializing and scaling transactions and configuring em
    for(int i = 0; i<t_n; i++) { 
        _trans[i] = init_trans(tx_buf[i], rx_buf[i], packet_size);
    }

    static int i = 1;

    for(;;) {

        //generating tx data arr values. 1-13 for data, 13-15 for crc
        for(int n = 1; n<DATA_SIZE; n++) tx_data[n] = (uint8_t)val;
        i++;
        val++; //seq 
        
    
        tx_data[PKT_PACE_IDX] = (uint8_t)pace_ms;  //store pace

        uint16_t crc_val = esp_rom_crc16_le(0, tx_data, PKT_SIZE - 2);

        tx_data[PKT_SIZE - 2] = (uint8_t)(crc_val & 0xFF); //low byte
        tx_data[PKT_SIZE - 1] = (uint8_t)(crc_val >> 8 & 0xFF); //high byte

        //clearing rx bufs and copying tx data into the allocated buf
        for(int i = 0; i<t_n; i++) {
            memcpy(tx_buf[i], tx_data, packet_size);
            memset(rx_buf[i], 0x00, packet_size);
        }

        for(int k = 0; k<t_n; k++) { //queuing all transactions and getting the addr of all
            CHECK_ERR(ret = spi_device_queue_trans(master_handle,&_trans[k], portMAX_DELAY), vTaskDelete(NULL));
            trans_addr[k] = &_trans[k];
        }
        

        #if VERBOSE_MASTER
            mutex_log('I', TAG, "All transactions successfully queued...");
            printf("Transaction buffer %d: ", i+1);
            ESP_LOG_BUFFER_HEX(TAG, tx_buf[i], packet_size);
        #endif

        for(int i = 0; i<t_n; i++) { //getting reuslt 
            CHECK_ERR(ret = spi_device_get_trans_result(master_handle,&trans_addr[i], portMAX_DELAY), vTaskDelete(NULL));
            #if VERBOSE_MASTER
                printf("Transaction buffer %d: ", i+1);
                ESP_LOG_BUFFER_HEX(TAG, tx_buf[i], packet_size);
            #endif
        }

        //read pid cmd sent from slave to then adjust 
        uint8_t cmd = rx_buf[0][PKT_PACE_IDX];
        if(cmd != 0) pace_ms = cmd;

        //resetting bufs to 0 so we can reuse them for all trans 
        for(int i = 0; i<t_n; i++) {
            memset(tx_buf[i], 0x00, packet_size);
            memset(rx_buf[i], 0x00, packet_size);
        }
        
        
        vTaskDelay(pdMS_TO_TICKS(pace_ms)); //actuator
    }

    for(int i = 0; i<t_n; i++) { //freeing
        free(tx_buf[i]);
        free(rx_buf[i]);
    }

    
}
