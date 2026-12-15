idf_component_register(SRCS "zigbee-chip.c"
                            "uart_comm.c"
                            "zigbee_coordinator.c"
                    INCLUDE_DIRS "."
                    REQUIRES driver freertos nvs_flash
                             esp-zigbee-lib esp-zboss-lib)
