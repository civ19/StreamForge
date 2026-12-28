idf_component_register(SRCS "main.c"
                            "spi_master_pipeline/spi_master.c"
                            "../../shared/utils/forge_log.c"
                            "../../shared/utils/dma_mgr.c"
                    
                    INCLUDE_DIRS "."
                                 "spi_master_pipeline"
                                 "../../shared/utils"
                                 "../../shared/pid"
                                 
                    REQUIRES driver
                             esp_driver_spi
                             esp_rom
                             esp_timer
                             
                             
                    )
