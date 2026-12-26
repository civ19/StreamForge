idf_component_register(SRCS "forge_log.c"
                            "dma_mgr.c"
                            "pid_task.c"
                       INCLUDE_DIRS "."
                                    "pid"
                       REQUIRES driver)
